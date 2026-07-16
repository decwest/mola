/*               _
 _ __ ___   ___ | | __ _
| '_ ` _ \ / _ \| |/ _` | Modular Optimization framework for
| | | | | | (_) | | (_| | Localization and mApping (MOLA)
|_| |_| |_|\___/|_|\__,_| https://github.com/MOLAorg/mola

 Copyright (C) 2018-2026 Jose Luis Blanco, University of Almeria,
                         and individual contributors.
 SPDX-License-Identifier: GPL-3.0
 See LICENSE for full license information.
*/

/**
 * @file   test_sensor_timestamps.cpp
 * @brief  Regression tests for ROS 2 sensor timestamp forwarding
 * @author Fumiya Takahashi
 * @date   Jul 16, 2026
 */

#include <mola_bridge_ros2/BridgeROS2.h>
#include <mola_kernel/interfaces/RawDataConsumer.h>
#include <mrpt/containers/yaml.h>
#include <mrpt/core/exceptions.h>
#include <mrpt/obs/CObservation.h>
#include <mrpt/obs/CObservationGPS.h>
#include <mrpt/obs/CObservationIMU.h>
#include <mrpt/ros2bridge/time.h>

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/imu.hpp>
#include <sensor_msgs/msg/nav_sat_fix.hpp>

#if defined(HAS_GPS_MSGS)
#include <gps_msgs/msg/gps_fix.hpp>
#endif

#include <chrono>
#include <condition_variable>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace
{
using namespace std::chrono_literals;

class ObservationSink : public mola::RawDataConsumer
{
 public:
  void onNewObservation(const mola::CObservation::ConstPtr& observation) override
  {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      observations_[observation->sensorLabel] = observation;
    }
    condition_.notify_all();
  }

  mola::CObservation::ConstPtr waitFor(
      const std::string& sensorLabel, const std::chrono::milliseconds timeout)
  {
    std::unique_lock<std::mutex> lock(mutex_);
    condition_.wait_for(
        lock, timeout, [this, &sensorLabel]() { return observations_.count(sensorLabel) != 0; });
    const auto found = observations_.find(sensorLabel);
    return found == observations_.end() ? nullptr : found->second;
  }

 private:
  std::mutex                                          mutex_;
  std::condition_variable                             condition_;
  std::map<std::string, mola::CObservation::ConstPtr> observations_;
};

template <typename MessageT>
void waitForSubscription(const std::shared_ptr<rclcpp::Publisher<MessageT>>& publisher)
{
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (publisher->get_subscription_count() == 0 && std::chrono::steady_clock::now() < deadline)
  {
    std::this_thread::sleep_for(10ms);
  }
  ASSERTMSG_(publisher->get_subscription_count() != 0, "Sensor subscription was not discovered");
}

template <typename MessageT>
mola::CObservation::ConstPtr publishAndWait(
    const std::shared_ptr<rclcpp::Publisher<MessageT>>& publisher, const MessageT& message,
    ObservationSink& sink, const std::string& sensorLabel)
{
  const auto                   deadline = std::chrono::steady_clock::now() + 5s;
  mola::CObservation::ConstPtr observation;
  do
  {
    publisher->publish(message);
    observation = sink.waitFor(sensorLabel, 50ms);
  } while (!observation && std::chrono::steady_clock::now() < deadline);

  ASSERTMSG_(observation != nullptr, "MOLA did not forward the published sensor observation");
  return observation;
}

template <typename MessageT>
void assertHeaderTimestampIsForwarded(
    const mola::CObservation::ConstPtr& observation, const MessageT& message)
{
  const auto expectedStamp = mrpt::ros2bridge::fromROS(message.header.stamp);
  ASSERT_(observation->timestamp == expectedStamp);
}

void testSensorHeaderTimestampsAreForwarded()
{
  ObservationSink  sink;
  mola::BridgeROS2 bridge;
  bridge.attachToDataConsumer(sink);

  std::string configText = R"yaml(
params:
  base_link_frame: base_link
  relocalize_from_topic: ''
  subscribe:
    - topic: /mola_bridge_ros2_test/imu
      msg_type: Imu
      output_sensor_label: test_imu
      fixed_sensor_pose: '0 0 0 0 0 0'
      use_fixed_sensor_pose: true
    - topic: /mola_bridge_ros2_test/nav_sat_fix
      msg_type: NavSatFix
      output_sensor_label: test_nav_sat_fix
      fixed_sensor_pose: '0 0 0 0 0 0'
      use_fixed_sensor_pose: true
)yaml";
#if defined(HAS_GPS_MSGS)
  configText += R"yaml(
    - topic: /mola_bridge_ros2_test/gps_fix
      msg_type: GpsFix
      output_sensor_label: test_gps_fix
      fixed_sensor_pose: '0 0 0 0 0 0'
      use_fixed_sensor_pose: true
)yaml";
#endif
  bridge.initialize(mrpt::containers::yaml::FromText(configText));

  auto node = std::make_shared<rclcpp::Node>("mola_bridge_ros2_sensor_timestamp_test");

  auto imuPublisher = node->create_publisher<sensor_msgs::msg::Imu>(
      "/mola_bridge_ros2_test/imu", rclcpp::SensorDataQoS());
  waitForSubscription(imuPublisher);
  sensor_msgs::msg::Imu imu;
  imu.header.frame_id       = "test_imu";
  imu.header.stamp.sec      = 42;
  imu.header.stamp.nanosec  = 123456789;
  imu.angular_velocity.z    = 0.25;
  const auto imuObservation = publishAndWait(imuPublisher, imu, sink, "test_imu");
  ASSERT_(std::dynamic_pointer_cast<const mrpt::obs::CObservationIMU>(imuObservation));
  assertHeaderTimestampIsForwarded(imuObservation, imu);

  auto navSatPublisher = node->create_publisher<sensor_msgs::msg::NavSatFix>(
      "/mola_bridge_ros2_test/nav_sat_fix", rclcpp::SensorDataQoS());
  waitForSubscription(navSatPublisher);
  sensor_msgs::msg::NavSatFix navSat;
  navSat.header.frame_id       = "test_gnss";
  navSat.header.stamp.sec      = 314;
  navSat.header.stamp.nanosec  = 159265358;
  const auto navSatObservation = publishAndWait(navSatPublisher, navSat, sink, "test_nav_sat_fix");
  ASSERT_(std::dynamic_pointer_cast<const mrpt::obs::CObservationGPS>(navSatObservation));
  assertHeaderTimestampIsForwarded(navSatObservation, navSat);

#if defined(HAS_GPS_MSGS)
  auto gpsPublisher = node->create_publisher<gps_msgs::msg::GPSFix>(
      "/mola_bridge_ros2_test/gps_fix", rclcpp::SensorDataQoS());
  waitForSubscription(gpsPublisher);
  gps_msgs::msg::GPSFix gps;
  gps.header.frame_id       = "test_gnss";
  gps.header.stamp.sec      = 271;
  gps.header.stamp.nanosec  = 828182845;
  const auto gpsObservation = publishAndWait(gpsPublisher, gps, sink, "test_gps_fix");
  ASSERT_(std::dynamic_pointer_cast<const mrpt::obs::CObservationGPS>(gpsObservation));
  assertHeaderTimestampIsForwarded(gpsObservation, gps);
#endif
}
}  // namespace

int main(int argc, char** argv)
{
  try
  {
    rclcpp::init(argc, argv);
    testSensorHeaderTimestampsAreForwarded();
    rclcpp::shutdown();
    std::cout << "Sensor timestamp forwarding tests passed.\n";
    return 0;
  }
  catch (const std::exception& e)
  {
    if (rclcpp::ok())
    {
      rclcpp::shutdown();
    }
    std::cerr << "Test failed: " << e.what() << '\n';
    return 1;
  }
}
