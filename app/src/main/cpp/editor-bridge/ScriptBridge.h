#pragma once

#include <string>

#include "core/Handle.h"

namespace vv {
class Json;
class Scene;
class VoniSystem;
class ScriptComp;

namespace bridge {
struct Host;

// Phase 1: engine-thread only. Reuses the canonical bridge fs result ring.
namespace script {
bool isCommand(const std::string& op);
std::string execute(const Host& host, const std::string& op, const Json& cmd,
                    Handle target, Json& data, bool& sceneChanged);
void describe(Json& component, VoniSystem* voni, Scene& scene, Handle target,
              const ScriptComp& sc);
} // namespace script
} // namespace bridge
} // namespace vv
