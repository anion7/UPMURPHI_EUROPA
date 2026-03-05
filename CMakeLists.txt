cmake_minimum_required(VERSION 3.14)
project(UPMURPHI_EUROPA VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# Sub-projects
# ---------------------------------------------------------------------------

# Integration layer (the core deliverable of this project)
add_subdirectory(integration)

# ---------------------------------------------------------------------------
# Install rules (optional)
# ---------------------------------------------------------------------------
install(TARGETS upm_europa
    RUNTIME DESTINATION bin
)
