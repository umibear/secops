# Run by `cmake --install`. The unit names the binary by its full path, which
# is only known once the prefix is: ~/.local for a try-out, /usr in a package.
set(SECOPS_EXEC "\"${CMAKE_INSTALL_PREFIX}/${secops_bindir}/secops\"")
set(unit "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/${secops_datadir}/systemd/user/secops-fetch.service")
configure_file("${secops_source}/share/secops-fetch.service.in" "${unit}" @ONLY)
list(APPEND CMAKE_INSTALL_MANIFEST_FILES "${unit}")
message(STATUS "Installing: ${unit}")
