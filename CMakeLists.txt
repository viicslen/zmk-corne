if(CONFIG_NICE_VIEW_PROFILE_NAMES)
  zephyr_library()
  zephyr_library_include_directories(${CMAKE_SOURCE_DIR}/include src)
  zephyr_library_sources(
    src/relay.c
    src/nice_view/custom_status_screen.c
    src/nice_view/util.c
    src/nice_view/bolt.c
  )

  if(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    zephyr_library_sources(src/nice_view/status.c)
  else()
    zephyr_library_sources(src/nice_view/peripheral_status.c src/nice_view/robot.c)
  endif()
endif()
