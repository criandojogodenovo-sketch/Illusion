// core/FsStorage.cpp — ProjectStorage sobre POSIX (NDK e CI Linux).
#include "core/FsStorage.h"
#include "platform/EngineLog.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <limits>
#include <map>
#include <sys/stat.h>
#include <unistd.h>

namespace vv {
namespace {

struct Fd {
    int value = -1;
    explicit Fd(int fd = -1) : value(fd) {}
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    ~Fd() { reset(-1); }
    int release() { const int fd = value; value = -1; return fd; }
    void reset(int fd) {
        if (value >= 0) {
            const int saved = errno;
            ::close(value);
            errno = saved;
        }
        value = fd;
    }
};

// Apenas a raiz configurada pelo host (confiável) pode usar um caminho
// absoluto. Descendentes são abertos com openat e O_NOFOLLOW em cada nível.
constexpr int kDirFlags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;

bool ensureRoot(const std::string& root) {
    // mkdir -p da raiz configurada; o open abaixo verifica o último nível.
    for (size_t i = 1; i <= root.size(); ++i) {
        if (i != root.size() && root[i] != '/') continue;
        if (::mkdir(root.substr(0, i).c_str(), 0775) != 0 && errno != EEXIST) {
            return false;
        }
    }
    return true;
}

int openProjectDir(const std::string& root, const std::string& dir, bool create) {
    if (root.empty() || root == "/" || root.find('\0') != std::string::npos ||
        (!dir.empty() && !validRelPath(dir))) {
        errno = EINVAL;
        return -1;
    }
    Fd fd(::open(root.c_str(), kDirFlags));
    if (fd.value < 0 && errno == ENOENT && create && ensureRoot(root)) {
        fd.reset(::open(root.c_str(), kDirFlags));
    }
    if (fd.value < 0) return -1;
    // Não confiar só na grafia da raiz configurada: "/.", "/tmp/.." ou
    // um alias pelo sistema de ficheiros também podem apontar para "/".
    struct stat project{}, system{};
    if (::fstat(fd.value, &project) != 0 || ::stat("/", &system) != 0) return -1;
    if (project.st_dev == system.st_dev && project.st_ino == system.st_ino) {
        errno = EINVAL;
        return -1;
    }
    for (size_t i = 0; i < dir.size();) {
        const auto slash = dir.find('/', i);
        const std::string name = dir.substr(i, slash == std::string::npos ? slash : slash - i);
        int next = ::openat(fd.value, name.c_str(), kDirFlags);
        if (next < 0 && errno == ENOENT && create &&
            (::mkdirat(fd.value, name.c_str(), 0775) == 0 || errno == EEXIST)) {
            next = ::openat(fd.value, name.c_str(), kDirFlags);
        }
        if (next < 0) return -1;
        fd.reset(next);
        if (slash == std::string::npos) break;
        i = slash + 1;
    }
    return fd.release();
}

int openParent(const std::string& root, const std::string& rel,
               bool create, std::string& leaf) {
    if (!validRelPath(rel)) {
        errno = EINVAL;
        return -1;
    }
    const auto slash = rel.rfind('/');
    leaf = slash == std::string::npos ? rel : rel.substr(slash + 1);
    return openProjectDir(root, slash == std::string::npos ? "" : rel.substr(0, slash), create);
}

bool statNoLink(int parent, const std::string& leaf, struct stat& st) {
    if (::fstatat(parent, leaf.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) return false;
    if (S_ISLNK(st.st_mode)) {
        errno = ELOOP;
        return false;
    }
    return true;
}

bool statProjectPath(const std::string& root, const std::string& rel, struct stat& st) {
    std::string leaf;
    Fd parent(openParent(root, rel, false, leaf));
    return parent.value >= 0 && statNoLink(parent.value, leaf, st);
}

int openRegular(const std::string& root, const std::string& rel, int flags, bool createParent) {
    std::string leaf;
    Fd parent(openParent(root, rel, createParent, leaf));
    if (parent.value < 0) return -1;
    // NONBLOCK evita bloquear se uma entrada for trocada por um FIFO;
    // só ficheiros regulares são entregues a chamadas de I/O.
    Fd file(::openat(parent.value, leaf.c_str(),
                     (flags & ~O_TRUNC) | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0666));
    if (file.value < 0) return -1;
    struct stat st{};
    if (::fstat(file.value, &st) != 0) return -1;
    if (!S_ISREG(st.st_mode)) {
        errno = EINVAL;
        return -1;
    }
    if ((flags & O_TRUNC) && ::ftruncate(file.value, 0) != 0) return -1;
    return file.release();
}

FILE* openFile(const std::string& root, const std::string& rel, int flags, bool createParent) {
    Fd fd(openRegular(root, rel, flags, createParent));
    if (fd.value < 0) return nullptr;
    FILE* f = ::fdopen(fd.value, (flags & O_WRONLY) ? "wb" : "rb");
    if (f) fd.release();
    return f;
}

bool writeWholeFile(const std::string& root, const std::string& rel,
                    const void* data, size_t n, bool exclusive) {
    FILE* f = openFile(root, rel, O_WRONLY | O_CREAT | (exclusive ? O_EXCL : O_TRUNC), true);
    if (!f) {
        const int error = errno;
        elog::warn("fs: %s '%.160s' — errno=%d (%s)",
                   exclusive ? "create" : "write", validRelPath(rel) ? rel.c_str() : "<inválido>",
                   error, std::strerror(error));
        return false;
    }
    const bool ok = n == 0 || std::fwrite(data, 1, n, f) == n;
    const int writeError = ok ? 0 : errno;
    const bool closed = std::fclose(f) == 0;
    if (!ok || !closed) {
        const int error = writeError ? writeError : (closed ? EIO : errno);
        elog::warn("fs: write/close '%.160s' — errno=%d (%s)", rel.c_str(),
                   error, std::strerror(error));
        return false;
    }
    elog::info("file: write %s — %zu bytes", rel.c_str(), n);
    return true;
}

std::map<int, FILE*>& fsStreams() {
    static std::map<int, FILE*> reg;
    return reg;
}
int fsNextHandle() {
    static int next = 1000;
    return next++;
}

} // namespace

FsStorage::FsStorage(std::string rootPath) : root_(std::move(rootPath)) {
    // Uma barra final faria open seguir um symlink apesar de O_NOFOLLOW.
    while (root_.size() > 1 && root_.back() == '/') root_.pop_back();
}

bool FsStorage::makeDirs(const std::string& relDir) {
    if (!validRelPath(relDir)) return false;
    const Fd dir(openProjectDir(root_, relDir, true));
    return dir.value >= 0;
}

bool FsStorage::exists(const std::string& relPath) const {
    struct stat st{};
    return statProjectPath(root_, relPath, st);
}

Presence FsStorage::probe(const std::string& relPath) const {
    struct stat st{};
    if (statProjectPath(root_, relPath, st)) return Presence::Present;
    // Só ENOENT é ausência confirmada; não criar por cima de "não sei".
    return errno == ENOENT ? Presence::Absent : Presence::Unknown;
}

bool FsStorage::writeText(const std::string& relPath, const std::string& text) {
    return writeBytes(relPath, text.data(), text.size());
}

bool FsStorage::writeNewText(const std::string& relPath, const std::string& text) {
    return writeWholeFile(root_, relPath, text.data(), text.size(), true);
}

bool FsStorage::readText(const std::string& relPath, std::string& out) const {
    FILE* f = openFile(root_, relPath, O_RDONLY, false);
    if (!f) return false;
    out.clear();
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    const bool ok = std::ferror(f) == 0;
    std::fclose(f);
    return ok;
}

bool FsStorage::writeBytes(const std::string& relPath, const void* data, size_t n) {
    return writeWholeFile(root_, relPath, data, n, false);
}

bool FsStorage::readBytes(const std::string& relPath, std::vector<u8>& out) const {
    FILE* f = openFile(root_, relPath, O_RDONLY, false);
    if (!f) return false;
    // Aloca uma vez a partir do MESMO descritor que vai ler, sem cópia.
    struct stat st{};
    if (::fstat(::fileno(f), &st) != 0 || st.st_size < 0 ||
        static_cast<u64>(st.st_size) > out.max_size()) {
        std::fclose(f);
        return false;
    }
    out.resize(static_cast<size_t>(st.st_size));
    const size_t got = out.empty() ? 0 : std::fread(out.data(), 1, out.size(), f);
    const bool ok = got == out.size() && std::ferror(f) == 0;
    if (!ok) out.clear();
    std::fclose(f);
    return ok;
}

bool FsStorage::statBytes(const std::string& relPath, u64& outBytes) const {
    struct stat st{};
    if (!statProjectPath(root_, relPath, st) || !S_ISREG(st.st_mode)) return false;
    outBytes = static_cast<u64>(st.st_size);
    return true;
}

bool FsStorage::readBytesAt(const std::string& relPath, u64 offset,
                            size_t len, std::vector<u8>& out) const {
    out.clear();
    if (!validRelPath(relPath)) return false;
    if (len == 0) return true;
    FILE* f = openFile(root_, relPath, O_RDONLY, false);
    if (!f) return false;
    if (offset > static_cast<u64>(std::numeric_limits<off_t>::max()) ||
        ::fseeko(f, static_cast<off_t>(offset), SEEK_SET) != 0) {
        std::fclose(f);
        return false;
    }
    out.resize(len);
    const size_t got = std::fread(out.data(), 1, len, f);
    const bool ok = got == len && std::ferror(f) == 0;
    if (!ok) out.clear();
    std::fclose(f);
    return ok;
}

bool FsStorage::openReadFd(const std::string& relPath, int* outFd, std::string& err) {
    if (!outFd) {
        err = "sem destino para o descritor";
        return false;
    }
    *outFd = openRegular(root_, relPath, O_RDONLY, false);
    if (*outFd < 0) {
        err = "open(" + relPath + ") falhou — errno " + std::to_string(errno);
        return false;
    }
    return true;  // propriedade do chamador
}

bool FsStorage::rename(const std::string& from, const std::string& to) {
    std::string src, dst;
    const Fd fromDir(openParent(root_, from, false, src));
    if (fromDir.value < 0) return false;
    const Fd toDir(openParent(root_, to, false, dst));
    if (toDir.value < 0) return false;
    struct stat st{};
    if (!statNoLink(fromDir.value, src, st) ||
        (!statNoLink(toDir.value, dst, st) && errno != ENOENT)) return false;
    if (::renameat(fromDir.value, src.c_str(), toDir.value, dst.c_str()) != 0) {
        const int error = errno;
        elog::error("fs: rename %s -> %s FALHOU — errno=%d (%s)",
                    from.c_str(), to.c_str(), error, std::strerror(error));
        return false;
    }
    return true;
}

bool FsStorage::listDirEntries(const std::string& relDir,
                               std::vector<ProjectDirEntry>& out) const {
    out.clear();
    if (!relDir.empty() && !validRelPath(relDir)) return false;
    Fd fd(openProjectDir(root_, relDir, false));
    DIR* d = fd.value >= 0 ? ::fdopendir(fd.value) : nullptr;
    if (d) fd.release();
    int error = d ? 0 : errno;
    if (d) {
        for (;;) {
            errno = 0;
            const dirent* e = ::readdir(d);
            if (!e) { error = errno; break; }
            const std::string name = e->d_name;
            if (!validRelPath(name)) continue;  // inclui . e ..
            struct stat st{};
            if (::fstatat(::dirfd(d), name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
                if (errno == ENOENT) continue;  // removido durante a enumeração
                error = errno;
                break;
            }
            if (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)) {
                out.push_back({name, S_ISDIR(st.st_mode)});
            }
        }
        ::closedir(d);
    }
    if (error) {
        auto log = error == ENOENT ? elog::info : elog::error;
        log("fs: list root='%.256s' dir='%.160s' errno=%d (%s)", root_.c_str(),
            relDir.empty() ? "<root>" : relDir.c_str(), error, std::strerror(error));
        out.clear();
        return false;
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    return true;
}

int FsStorage::openWriteStream(const std::string& relPath) {
    FILE* f = openFile(root_, relPath, O_WRONLY | O_CREAT | O_TRUNC, false);
    if (!f) {
        elog::error("fs: writeStream open '%s' FALHOU (errno=%d)", relPath.c_str(), errno);
        return -1;
    }
    const int h = fsNextHandle();
    fsStreams()[h] = f;
    return h;
}

bool FsStorage::writeStreamChunk(int handle, const void* data, size_t n) {
    auto& reg = fsStreams();
    const auto it = reg.find(handle);
    return it != reg.end() && (n == 0 || std::fwrite(data, 1, n, it->second) == n);
}

void FsStorage::closeWriteStream(int handle) {
    auto& reg = fsStreams();
    const auto it = reg.find(handle);
    if (it == reg.end()) return;
    std::fclose(it->second);
    reg.erase(it);
}

f64 FsStorage::modifiedTime(const std::string& relPath) const {
    struct stat st{};
    if (!statProjectPath(root_, relPath, st) || !S_ISREG(st.st_mode)) return -1.0;
    return static_cast<f64>(st.st_mtime);
}

bool FsStorage::remove(const std::string& relPath) {
    std::string leaf;
    const Fd parent(openParent(root_, relPath, false, leaf));
    struct stat st{};
    if (parent.value < 0 || !statNoLink(parent.value, leaf, st) ||
        ::unlinkat(parent.value, leaf.c_str(), S_ISDIR(st.st_mode) ? AT_REMOVEDIR : 0) != 0) {
        elog::error("fs: remove '%s' FALHOU (errno=%d)", relPath.c_str(), errno);
        return false;
    }
    return true;
}

} // namespace vv
