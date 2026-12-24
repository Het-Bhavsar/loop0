board_runner_args(jlink "--device=AMA4B2KP-KXR" "--iface=swd" "--speed=1000")
include(${ZEPHYR_BASE}/boards/common/jlink.board.cmake)
