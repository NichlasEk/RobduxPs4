#pragma once
#include <string>
namespace cordial {
// Bootstrap-only: a canonical absolute directory, before the first guest path
// operation. Later calls fail with EBUSY; guest chdir/fchdir are not implemented.
bool set_initial_guest_directory(const char* directory);
bool guest_path(const char* path, std::string& absolute);
bool guest_directory(std::string& directory);
}
