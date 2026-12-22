if(CONFIG_ZMK_DISPLAY AND CONFIG_NICE_VIEW_WIDGET_STATUS)
  zephyr_library_include_directories(${CMAKE_SOURCE_DIR}/include)
  zephyr_library_sources(custom_status_screen.c)
  
   if(CONFIG_ZMK_SPLIT_ROLE_CENTRAL AND CONFIG_BT_EXT_ADV)
        zephyr_library_sources(studiomax_cyd_adv.c)
    endif()
    
   if(CONFIG_ZMK_SPLIT_ROLE_CENTRAL AND CONFIG_BT_GATT_CLIENT)
        zephyr_library_sources(studiomax_dashboard_tx.c)
   endif()
   
  zephyr_library_sources(widgets/bolt.c)
  zephyr_library_sources(widgets/util.c)

  if(NOT CONFIG_ZMK_SPLIT OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    zephyr_library_sources(widgets/status.c)
  else()
    zephyr_library_sources(widgets/art.c)
    zephyr_library_sources(widgets/peripheral_status.c)
  endif()
endif()
