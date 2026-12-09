# test-plugin needs no display; the editor tests need one (X11 or Wayland;
# CI runs them under xvfb-run).
set(PLUGIN $<TARGET_FILE:nm-vpn-plugin-outline>)

add_executable(test-plugin test-plugin.c)
target_link_libraries(test-plugin PRIVATE outline-utils)
add_dependencies(test-plugin nm-vpn-plugin-outline)
add_test(NAME plugin COMMAND test-plugin ${PLUGIN})

foreach(gtk 3 4)
    if(WITH_GTK${gtk})
        add_executable(test-editor-gtk${gtk} test-editor.c)
        target_link_libraries(test-editor-gtk${gtk} PRIVATE outline-utils PkgConfig::GTK${gtk})
        add_dependencies(test-editor-gtk${gtk} nm-vpn-plugin-outline)
        add_test(NAME editor-gtk${gtk} COMMAND test-editor-gtk${gtk} ${PLUGIN})
    endif()
endforeach()
if(WITH_GTK3)
    add_dependencies(test-editor-gtk3 nm-vpn-plugin-outline-editor)
    add_test(NAME auth-dialog COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/test-auth-dialog.sh $<TARGET_FILE:nm-outline-auth-dialog>)
endif()
if(WITH_GTK4)
    add_dependencies(test-editor-gtk4 nm-gtk4-vpn-plugin-outline-editor)
endif()

# The editor tests exit 77 without a display.
foreach(t editor-gtk3 editor-gtk4)
    if(TEST ${t})
        set_tests_properties(${t} PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endforeach()
