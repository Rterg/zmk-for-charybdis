if(CONFIG_KEYPEEK_PERS_BATTERY)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/battery_notifier.c)
endif()
