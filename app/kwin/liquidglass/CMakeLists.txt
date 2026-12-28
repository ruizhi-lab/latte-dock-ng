kcoreaddons_add_plugin(latteliquidglass
    SOURCES
        liquidglass.cpp
        main.cpp
    INSTALL_NAMESPACE "kwin/effects/plugins"
)

target_link_libraries(latteliquidglass PRIVATE
    KWin::kwin
    Qt6::DBus
    KF6::CoreAddons
)
