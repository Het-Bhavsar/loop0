# MCUboot's own sample keys are public: anyone could sign firmware for the band with them
if(SB_CONFIG_BOOTLOADER_MCUBOOT)
  get_filename_component(key_dir "${SB_CONFIG_BOOT_SIGNATURE_KEY_FILE}" DIRECTORY)
  if("${SB_CONFIG_BOOT_SIGNATURE_KEY_FILE}" STREQUAL "" OR "${key_dir}" STREQUAL "${ZEPHYR_MCUBOOT_MODULE_DIR}")
    message(FATAL_ERROR "Make your own signing key and pass it: -DSB_CONFIG_BOOT_SIGNATURE_KEY_FILE='\"/path/key.pem\"'")
  endif()
endif()
