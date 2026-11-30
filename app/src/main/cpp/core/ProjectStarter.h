#pragma once

namespace vv {

// Wire IDs shared with VvProjects.StarterModel. Never stored in project.goni.
enum class ProjectStarter { Empty = 0, Basic = 1, Platform = 2 };

constexpr ProjectStarter projectStarterFromId(int id) {
    switch (id) {
        case 1: return ProjectStarter::Basic;
        case 2: return ProjectStarter::Platform;
        default: return ProjectStarter::Empty;
    }
}

} // namespace vv
