if(CONFIG_KEYPEEK_PERS_TRACKBALL)
  target_sources(app PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src/trackball.c
    ${CMAKE_CURRENT_LIST_DIR}/src/behavior_to_slow.c)
endif()
