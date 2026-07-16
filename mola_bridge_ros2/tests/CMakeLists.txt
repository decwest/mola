# Unit tests for mola_bridge_ros2

mola_add_test(
  TARGET test-sensor-timestamps
  SOURCES test_sensor_timestamps.cpp
  LINK_LIBRARIES
    mola::mola_bridge_ros2
    mola::mola_kernel
    mrpt::maps
    mrpt::ros2bridge
)

if(gps_msgs_FOUND)
  target_compile_definitions(test-sensor-timestamps PRIVATE HAS_GPS_MSGS)
endif()
