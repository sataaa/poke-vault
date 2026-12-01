#include "Paths.hpp"

#include "../platform/Fs.hpp"

namespace pv::app {

DataPaths DataPaths::standard() { return DataPaths{platform::local_app_data() / "PokeVault"}; }

} // namespace pv::app
