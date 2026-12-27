set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

if(NOT GTK_FOUND OR GTK_VERSION VERSION_LESS 3)
  message(FATAL_ERROR "RhinoSSH needs the GTK 3 development files")
endif()

add_sources_from_current_dir(utils
  utils/arm_arch_queries.c
  utils/block_signal.c
  utils/cloexec.c
  utils/cmdline_arg.c
  utils/dputs.c
  utils/filename.c
  utils/fontspec.c
  utils/getticks.c
  utils/get_username.c
  utils/keysym_to_unicode.c
  utils/make_dir_and_check_ours.c
  utils/make_dir_path.c
  utils/make_spr_sw_abort_errno.c
  utils/nonblock.c
  utils/open_for_write_would_lose_data.c
  utils/pgp_fingerprints.c
  utils/pollwrap.c
  utils/signal.c
  utils/subprocess_waiter.c
  utils/x11_ignore_error.c
  ../utils/ltime.c
  utils/align_label_left.c
  utils/buildinfo_gtk_version.c
  utils/get_label_text_dimensions.c
  utils/get_x11_display.c
  utils/our_dialog.c
  utils/string_width.c
  columns.c)
add_sources_from_current_dir(eventloop
  cliloop.c uxsel.c)
add_sources_from_current_dir(console
  console.c)
add_sources_from_current_dir(settings
  storage.c)
add_sources_from_current_dir(network
  network.c fd-socket.c agent-socket.c peerinfo.c local-proxy.c x11.c)
add_sources_from_current_dir(sshcommon
  noise.c)
add_sources_from_current_dir(sshclient
  gss.c agent-client.c sharing.c)
add_sources_from_current_dir(sftpclient
  sftp.c)
add_sources_from_current_dir(otherbackends
  serial.c)
add_sources_from_current_dir(guiterminal
  window.c unifont.c dialog.c config-gtk.c gtk-common.c config-unix.c unicode.c printing.c)
add_dependencies(guiterminal generated_licence_h) # dialog.c uses licence.h

set(RHINO ${CMAKE_SOURCE_DIR}/..)
find_program(GLIB_COMPILE_RESOURCES glib-compile-resources REQUIRED)
add_custom_command(OUTPUT ${GENERATED_SOURCES_DIR}/rhinossh_res.c
  COMMAND ${GLIB_COMPILE_RESOURCES} --generate-source
    --sourcedir=${RHINO} --target=${GENERATED_SOURCES_DIR}/rhinossh_res.c
    ${RHINO}/rhinossh.gresource.xml
  DEPENDS ${RHINO}/rhinossh.gresource.xml ${RHINO}/rhinossh.png)

add_executable(rhinossh
  putty.c
  main-gtk-simple.c
  ${CMAKE_SOURCE_DIR}/pageant.c
  ${CMAKE_SOURCE_DIR}/aqsync.c
  ${RHINO}/rhinossh_adb.c
  ${RHINO}/rhinossh_agent.c
  ${RHINO}/rhinossh_clipring.c
  ${RHINO}/rhinossh_content.c
  ${RHINO}/rhinossh_crypt.c
  ${RHINO}/rhinossh_import.c
  ${RHINO}/rhinossh_msgbox.c
  ${RHINO}/rhinossh_recent.c
  ${RHINO}/rhinossh_rutty.c
  ${RHINO}/rhinossh_settings.c
  ${RHINO}/rhinossh_sidebar.c
  ${RHINO}/rhinossh_term.c
  ${RHINO}/rhinossh_theme.c
  ${RHINO}/rhinossh_transfer.c
  ${RHINO}/rhinossh_urls.c
  ${RHINO}/rhinossh_zmodem.c
  ${RHINO}/../rhinossh_logins.c
  ${GENERATED_SOURCES_DIR}/rhinossh_res.c
  ${CMAKE_SOURCE_DIR}/stubs/no-console.c)
be_list(rhinossh RhinoSSH SSH SERIAL OTHERBACKENDS)
target_link_libraries(rhinossh
  guiterminal eventloop sshclient otherbackends settings
  network crypto utils
  ${GTK_LIBRARIES} ${X11_LIBRARIES} ${X11_Xrender_LIB})
set_target_properties(rhinossh
  PROPERTIES LINK_INTERFACE_MULTIPLICITY 2)

add_executable(rhinossh-pscp
  ${CMAKE_SOURCE_DIR}/pscp.c
  unicode.c
  no-gtk.c
  ${RHINO}/rhinossh_crypt.c)
be_list(rhinossh-pscp PSCP SSH)
target_link_libraries(rhinossh-pscp
  sftpclient eventloop console sshclient settings network crypto utils
  ${platform_libraries})
install(TARGETS rhinossh rhinossh-pscp DESTINATION bin)
