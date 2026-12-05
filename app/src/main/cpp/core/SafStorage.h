#pragma once
// core/SafStorage.h — ProjectStorage sobre SAF (F5.4, Gestor de Projetos).
//
// A MESMA interface que o FsStorage (F5-A) implementou — nada acima dela
// muda: Project::openOrCreate cria manifesto+cenas, o editor grava/lê,
// o ResourceManager resolve assets, o import escreve meshes/textures.
// A diferença é só ONDE os bytes vivem: dentro da pasta que o utilizador
// escolheu no Gestor de Projetos (URI de árvore SAF com permissão
// persistente), em vez do app-private.
//
// RESOLUÇÃO DE CAMINHOS: o native não constrói URIs — caminha pela árvore
// com SafIo::resolveChild/list e GUARDA o URI de cada dir/ficheiro
// resolvido (caches). Escrever num ficheiro existente REUTILIZA o URI
// (create com nome duplicado criaria "nome (1)" — nunca duplicamos).
// makeDirs/escrita criam os diretórios em falta (semântica mkdir -p).
//
// Threading: 1.2.10 (FASE 3.1) — os métodos públicos são SERIALADOS por
// um mutex RECURSIVO (as caches dirUris_/fileUris_ e o mapa de write
// streams não eram thread-safe; o conversor já serializava os seus
// acessos por fora — ver o comentário rangeMu em GmeshV3Stream.cpp — e a
// regra passa a viver AQUI, na fonte). O I/O content:// por baixo corre
// no worker "goni-io" (SafDispatch — o JniSafIo do device), com espera
// limitada; os callers (tick, jobs de import, thumbs) nunca seguram o
// mutex MAIS do que o op dele próprio.
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "core/ProjectStorage.h"
#include "platform/SafIo.h"

namespace vv {

class SafStorage final : public ProjectStorage {
public:
    // io_ não é dono (o JniSafIo é um singleton do StorageBridge; nos
    // testes, o FakeSafIo vive no caso)
    SafStorage(storage::SafIo* io, std::string treeUri);

    std::string root() const override { return root_; }   // URI da árvore
    const char* storageKind() const override { return "SAF"; }

    bool makeDirs(const std::string& relDir) override;
    bool exists(const std::string& relPath) const override;
    // F5.4-hotfix: tri-estado — resolveChild sobre o pai; exceção/recusa do
    // provider → Unknown (NUNCA "não existe" por erro alheio)
    Presence probe(const std::string& relPath) const override;
    bool writeText(const std::string& relPath, const std::string& text) override;
    bool writeNewText(const std::string& relPath, const std::string& text) override;
    bool readText(const std::string& relPath, std::string& out) const override;
    bool writeBytes(const std::string& relPath, const void* data, size_t n) override;
    bool readBytes(const std::string& relPath, std::vector<u8>& out) const override;

    // 0.10-M (PASSO 3B): o range real (openFd + lseek + read exatos)
    bool readBytesAt(const std::string& relPath, u64 offset, size_t len,
                     std::vector<u8>& out) const override;

    // 0.10-M (SAF-STREAM) — O FD DO BRIDGE: resolve o URI e abre por
    // io_->openFd(uri, "r") — no device é o VvActivity.bridgeOpenFd
    // (ContentResolver.openFileDescriptor + detachFd). O conversor
    // streaming mapeia POR FD (mmap sem caminho); o chamador FECHA.
    bool openReadFd(const std::string& relPath, int* outFd,
                    std::string& err) override;

    // 0.10.6 (SAF-SEAM) — A QUARENTENA sob SAF: a interface SafIo não tem
    // renameDocument — o rename é CÓPIA STREAMING por fd (UMA abertura de
    // leitura + o write stream do destino) seguida do remove da origem.
    // O degradado honesto: paga os bytes UMA vez, num caminho patológico
    // (o asset corrompido que sai do catálogo).
    bool rename(const std::string& from, const std::string& to) override;

    // 0.8.10 — escrita STREAMING real (fd SAF aberto até ao close)
    int  openWriteStream(const std::string& relPath) override;
    bool writeStreamChunk(int handle, const void* data, size_t n) override;
    void closeWriteStream(int handle) override;
    // 0.8.10 — remove ficheiro (setting "largar a fonte")
    bool remove(const std::string& relPath) override;
    bool listDirEntries(const std::string& relDir,
                       std::vector<ProjectDirEntry>& out) const override;
    bool listDir(const std::string& relDir, std::vector<std::string>& out) const override {
        return listDirFiles(relDir, out);
    }

private:
    // resolve o URI de um diretório ("" = raiz); createMissing=true cria os
    // segmentos em falta (mkdir -p via createDocument DIR)
    // 0.10.7 SELEÇÃO-ÚNICA: `absent` (opcional) diz «a pasta NÃO existe» —
    // o listDir usa para registar I (pasta ausente é estado esperado, não
    // erro) em vez do E fantasma que o dono via ao abrir o catálogo
    bool resolveDir(const std::string& relDir, bool createMissing,
                    std::string& outUri, std::string& err,
                    bool* absent = nullptr) const;
    // resolve o URI de um ficheiro; createMissing=true cria no pai
    bool resolveFile(const std::string& relPath, bool createMissing,
                     std::string& outUri, std::string& err) const;
    static const char* mimeForName(const std::string& name);

    storage::SafIo* io_ = nullptr;
    std::string root_;
    mutable std::map<std::string, std::string> dirUris_;   // relDir → docUri
    mutable std::map<std::string, std::string> fileUris_;  // relPath → docUri
    // 1.2.10: serializa TODOS os métodos públicos (as caches em cima e o
    // safStreams() do .cpp — o import worker e o tick partilham ESTE
    // storage). RECURSIVO: o rename chama os próprios métodos públicos
    mutable std::recursive_mutex mu_;
};

} // namespace vv
