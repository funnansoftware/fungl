add_library(fungl_assets)
add_library(fungl::assets ALIAS fungl_assets)
set_target_properties(fungl_assets PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_sources(fungl_assets
    PRIVATE Cache.cpp
    PUBLIC FILE_SET cxx_modules TYPE CXX_MODULES FILES
        Cache.ixx
        Module.ixx
)
target_link_libraries(fungl_assets PUBLIC fungl)
