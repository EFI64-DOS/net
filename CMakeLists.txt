target_sources(KERNEL.EXE PRIVATE src/command.c src/hal.c src/intel.c src/realtek.c src/forcedeth.c)
target_include_directories(KERNEL.EXE PRIVATE include)

# Shared with out-of-tree kernel drivers. Ethernet internals stay private.
install(FILES include/efi64dos/hal.h include/efi64dos/pci.h
        DESTINATION include/efi64dos COMPONENT DriverHAL)
install(FILES LICENSE.MIT DESTINATION share/doc/efi64dos/net RENAME LICENSE COMPONENT DriverHAL)
set_source_files_properties(src/forcedeth.c TARGET_DIRECTORY KERNEL.EXE PROPERTIES COMPILE_DEFINITIONS "${NEWLIB_CLOCK_FEATURES}")
