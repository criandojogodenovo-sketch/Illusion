#include "editor-bridge/ScriptBridge.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <unistd.h>

#include "components/ScriptComp.h"
#include "core/Json.h"
#include "core/Scene.h"
#include "core/VoniSystem.h"
#include "editor-bridge/EditorBridge.h"
#include "ui/ScriptEditor.h"

namespace vv::bridge::script {
namespace {
constexpr size_t kMaxSource = 128 * 1024;
const char* kSizeError = "O script excede 128 KiB.";

bool validPath(const std::string& path) {
    return path.size() > 5 && path.size() <= 1024 &&
        path.compare(path.size() - 5, 5, ".voni") == 0 &&
        std::none_of(path.begin(), path.end(), [](unsigned char c) {
            return c < 32 || c == 127 || c == ':';
        }) && validRelPath(path);
}

// The compiler takes a C string and Android decodes a UTF-8 JSON snapshot.
// Refuse invalid text rather than truncating on NUL or replacing bytes.
bool validText(const std::string& text) {
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = text[i++];
        if (c == 0) return false;
        if (c < 0x80) continue;
        unsigned width = 0, cp = 0, min = 0;
        if (c >= 0xc2 && c <= 0xdf) { width = 1; cp = c & 31; min = 0x80; }
        else if (c >= 0xe0 && c <= 0xef) { width = 2; cp = c & 15; min = 0x800; }
        else if (c >= 0xf0 && c <= 0xf4) { width = 3; cp = c & 7; min = 0x10000; }
        else return false;
        if (text.size() - i < width) return false;
        for (unsigned j = 0; j < width; ++j) {
            const unsigned char next = text[i++];
            if ((next & 0xc0) != 0x80) return false;
            cp = (cp << 6) | (next & 63);
        }
        if (cp < min || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return false;
    }
    return true;
}

std::string validateSource(const std::string& text) {
    if (text.size() > kMaxSource) return kSizeError;
    if (!validText(text)) return "O script não é texto UTF-8 válido.";
    return {};
}

std::string readSource(ProjectStorage& storage, const std::string& rel,
                       std::string& text) {
    struct Fd {
        int value = -1;
        ~Fd() { if (value >= 0) ::close(value); }
    } fd;
    std::string detail;
    if (storage.openReadFd(rel, &fd.value, detail) && fd.value >= 0) {
        char buf[4096];
        while (true) {
            const ssize_t n = ::read(fd.value, buf, sizeof(buf));
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) return "Não foi possível ler o ficheiro de script.";
            if (n == 0) break;
            if (static_cast<size_t>(n) > kMaxSource - text.size()) return kSizeError;
            text.append(buf, static_cast<size_t>(n));
        }
    } else {
        // Non-FD stores may only be read if their stat can enforce the cap.
        u64 size = 0;
        if (!storage.statBytes(rel, size)) return "Ficheiro de script ausente ou ilegível.";
        if (size > kMaxSource) return kSizeError;
        if (!storage.readText(rel, text)) return "Não foi possível ler o ficheiro de script.";
    }
    return validateSource(text);
}

void openData(Json& data, const std::string& rel, const std::string& text) {
    data = Json::makeObject();
    data.addMember("rel", Json::makeString(rel));
    data.addMember("text", Json::makeString(text));
}

Json diagnosticData(const voni::Error& err) {
    Json data = Json::makeObject();
    data.addMember("line", Json::makeNumber(err.line));
    data.addMember("message", Json::makeString(err.message));
    return data;
}

voni::Error checkSource(const std::string& text) {
    voni::Error err;
    (void)voni::Script::compile(text.c_str(), err);
    return err;
}

bool editableType(voni::Type type) {
    using T = voni::Type;
    return type == T::Int || type == T::Num || type == T::Bool || type == T::Txt;
}

Json exportData(const voni::ExportedVar& var, bool running) {
    using T = voni::Type;
    Json exportJson = Json::makeObject();
    exportJson.addMember("name", Json::makeString(var.name));
    const char* type = "other";
    Json value = Json::makeString(voni::valueText(var.value));
    bool encodable = true;
    if (var.type == T::Int) {
        constexpr i64 safe = 9007199254740991LL;
        type = "number";
        encodable = var.value.i >= -safe && var.value.i <= safe;
        if (encodable) value = Json::makeNumber(static_cast<f64>(var.value.i));
    } else if (var.type == T::Num) {
        type = "number";
        encodable = std::isfinite(var.value.n);
        if (encodable) value = Json::makeNumber(var.value.n);
    } else if (var.type == T::Bool) {
        type = "bool";
        value = Json::makeBool(var.value.b);
    } else if (var.type == T::Txt) {
        type = "string";
    }
    exportJson.addMember("type", Json::makeString(type));
    exportJson.addMember("value", std::move(value));
    exportJson.addMember("valueText", Json::makeString(voni::valueText(var.value)));
    exportJson.addMember("writable", Json::makeBool(running && encodable && editableType(var.type)));
    return exportJson;
}

std::string setExport(const Host& host, Handle h, const Json& cmd, Json& data) {
    if (!host.voni || !host.voni->running(h)) return "O script não está em execução.";
    const Json* name = cmd.find("name");
    const Json* value = cmd.find("value");
    if (!name || name->type != Json::Type::String || name->string.empty() || !value) {
        return "Nome e valor exportado são obrigatórios.";
    }
    // Script::setVar also accepts private globals; expose only @+ names.
    const auto vars = host.voni->exported(*host.scene, h);
    const auto it = std::find_if(vars.begin(), vars.end(), [&](const auto& var) {
        return var.name == name->string;
    });
    if (it == vars.end()) return "A variável não é exportada pelo script.";
    using T = voni::Type;
    using J = Json::Type;
    voni::Value v;
    if (it->type == T::Int && value->type == J::Number) {
        constexpr f64 safe = 9007199254740991.0;
        const f64 n = value->number;
        if (!std::isfinite(n) || n < -safe || n > safe || std::floor(n) != n) {
            return "A variável requer um inteiro representável.";
        }
        v = voni::Value::ofInt(static_cast<i64>(n));
    } else if (it->type == T::Num && value->type == J::Number && std::isfinite(value->number)) {
        v = voni::Value::ofNum(value->number);
    } else if (it->type == T::Txt && value->type == J::String &&
               validateSource(value->string).empty()) {
        v = voni::Value::ofTxt(value->string);
    } else if (it->type == T::Bool && value->type == J::Bool) {
        v = voni::Value::ofBool(value->boolean);
    } else {
        return "O valor não corresponde ao tipo da variável exportada.";
    }
    voni::Error err;
    if (!host.voni->setExportedVar(*host.scene, h, it->name, v, err)) return err.message;
    data = Json::makeBool(true);
    return {};
}
} // namespace

bool isCommand(const std::string& op) {
    return op == "scriptOpen" || op == "scriptCreate" || op == "scriptAttach" ||
           op == "scriptSave" || op == "scriptCheck" || op == "scriptSetExport" ||
           op == "scriptRun" || op == "scriptStop";
}

std::string execute(const Host& host, const std::string& op, const Json& cmd,
                    Handle target, Json& data, bool& sceneChanged) {
    const Json* source = cmd.find("text");
    if (op == "scriptCheck" || op == "scriptSave") {
        if (!source || source->type != Json::Type::String) return "Falta o texto do script.";
        if (auto err = validateSource(source->string); !err.empty()) return err;
    }
    if (op == "scriptCheck") {
        data = diagnosticData(checkSource(source->string));
        return {};
    }
    ScriptComp* sc = nullptr;
    const bool hasTarget = cmd.find("handle") != nullptr;
    if (hasTarget) {
        if (!target.valid()) return "Identificador do TIC inválido.";
        Tic* tic = host.scene ? host.scene->get(target) : nullptr;
        if (!tic) return "O TIC já não existe na cena.";
        sc = tic->getComponent<ScriptComp>();
        if (!sc) return "O TIC não tem componente Script.";
    }
    if (op == "scriptSetExport" || op == "scriptRun" || op == "scriptStop") {
        if (!sc) return "Este comando precisa de um TIC com componente Script.";
        if (!host.voni) return "A execução de script não está disponível.";
        if (op == "scriptSetExport") return setExport(host, target, cmd, data);
        voni::Error err;
        if (op == "scriptRun") host.voni->editorStart(*host.scene, target, err);
        else host.voni->editorStop(target);
        data = diagnosticData(err);
        return {};
    }

    const Json* path = cmd.find("rel");
    if (path && path->type != Json::Type::String) return "Caminho de script inválido.";
    const std::string rel = path ? path->string : (sc ? sc->sourceFile : std::string{});
    if (op == "scriptAttach" && !sc) return "Escolhe um TIC com componente Script.";
    if (sc && (op == "scriptOpen" || op == "scriptSave") && rel != sc->sourceFile) {
        return "O ficheiro já não está associado a este TIC.";
    }

    const auto commit = [&](Handle handle, const std::string& text) {
        ScriptComp* current = host.scene->components().scripts().find(handle);
        if (!current || (current->sourceSaved && current->source == text)) return;
        // An existing VM keeps its state until Run/next Play; save is not Run.
        if (editor::scriptwin::saveSource(*host.scene, handle, text)) sceneChanged = true;
    };
    if (rel.empty() && sc && op == "scriptOpen") {
        editor::scriptwin::State editor;
        editor::scriptwin::open(editor, *host.scene, target);
        const std::string& text = sc->sourceSaved ? sc->source : editor.buf;
        if (auto err = validateSource(text); !err.empty()) return err;
        openData(data, rel, text);
        return {};
    }
    if (rel.empty() && sc && op == "scriptSave") {
        commit(target, source->string);
        data = diagnosticData(checkSource(source->string));
        data.addMember("rel", Json::makeString(rel));
        return {};
    }
    if (!validPath(rel)) return "Usa um caminho relativo do projeto terminado em .voni.";
    ProjectStorage* storage = host.storage ? host.storage() : nullptr;
    if (!storage) return "Não há projeto aberto.";

    std::string text;
    if (op == "scriptCreate") {
        const auto presence = storage->probe(rel);
        if (presence != Presence::Absent) {
            return presence == Presence::Present ? "Já existe um ficheiro com esse nome."
                                                  : "Não foi possível verificar se o ficheiro existe.";
        }
        const size_t slash = rel.rfind('/');
        if (slash != std::string::npos && !storage->makeDirs(rel.substr(0, slash))) {
            return "Não foi possível criar a pasta do script.";
        }
        text = editor::scriptwin::kSkeleton;
        if (!storage->writeNewText(rel, text)) {
            return "Não foi possível criar o ficheiro de script sem substituir um existente.";
        }
    } else if (op == "scriptSave") {
        if (storage->probe(rel) != Presence::Present) return "Não foi possível confirmar o ficheiro para guardar.";
        if (!storage->writeText(rel, source->string)) return "Não foi possível guardar o ficheiro de script.";
        if (host.scene) {
            host.scene->forEachActive([&](const Tic& tic) {
                const ScriptComp* linked = tic.getComponent<ScriptComp>();
                if (linked && linked->sourceFile == rel) commit(tic.handle, source->string);
            });
        }
        data = diagnosticData(checkSource(source->string));
        data.addMember("rel", Json::makeString(rel));
        return {};
    } else if (auto err = readSource(*storage, rel, text); !err.empty()) {
        return err;
    }
    if (sc && (op == "scriptCreate" || op == "scriptAttach")) {
        if (sc->sourceFile != rel) {
            sc->sourceFile = rel;
            sceneChanged = true;
        }
        commit(target, text);
    }
    openData(data, rel, text);
    return {};
}

void describe(Json& component, VoniSystem* voni, Scene& scene, Handle target,
              const ScriptComp& sc) {
    component.addMember("file", Json::makeString(sc.sourceFile));
    component.addMember("hasSource", Json::makeBool(sc.sourceSaved || !sc.source.empty()));
    const bool running = voni && voni->running(target);
    component.addMember("running", Json::makeBool(running));
    component.addMember("diagnostic", diagnosticData(voni ? voni->diagnostic(target)
                                                           : voni::Error::fine()));
    Json exports = Json::makeArray();
    if (voni) {
        for (const auto& var : voni->exported(scene, target)) {
            exports.addItem(exportData(var, running));
        }
    }
    component.addMember("exports", std::move(exports));
}
} // namespace vv::bridge::script
