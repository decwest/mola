/*               _
 _ __ ___   ___ | | __ _
| '_ ` _ \ / _ \| |/ _` | Modular Optimization framework for
| | | | | | (_) | | (_| | Localization and mApping (MOLA)
|_| |_| |_|\___/|_|\__,_| https://github.com/MOLAorg/mola

 Copyright (C) 2018-2026, Jose Luis Blanco, University of Almeria,
                         and individual contributors.
 SPDX-License-Identifier: GPL-3.0
 See LICENSE for full license information.
*/

#include <mola_kernel/interfaces/ExecutableBase.h>
#include <mola_launcher/MolaLauncherApp.h>
#include <mrpt/containers/yaml.h>

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace mola
{
class TestShutdownRequester : public ExecutableBase
{
  DEFINE_MRPT_OBJECT(TestShutdownRequester, mola)

 public:
  void initialize(const mrpt::containers::yaml&) override {}
  void spinOnce() override { requestShutdown(); }
};

class TestLateOnQuitFailure : public ExecutableBase
{
  DEFINE_MRPT_OBJECT(TestLateOnQuitFailure, mola)

 public:
  void initialize(const mrpt::containers::yaml&) override {}
  void spinOnce() override {}
  void onQuit() override
  {
    // Ensure spin() has observed the other module's shutdown request before
    // this executor reports its failure. This covers the join-before-read
    // ordering, not only exceptions that initiate shutdown themselves.
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    throw std::runtime_error("late onQuit failure");
  }
};
}  // namespace mola

IMPLEMENTS_MRPT_OBJECT(TestShutdownRequester, mola::ExecutableBase, mola)
IMPLEMENTS_MRPT_OBJECT(TestLateOnQuitFailure, mola::ExecutableBase, mola)

int main()
{
  MOLA_REGISTER_MODULE(mola::TestShutdownRequester);
  MOLA_REGISTER_MODULE(mola::TestLateOnQuitFailure);

  const auto config = mrpt::containers::yaml::FromText(R"yaml(
modules:
  - name: request_shutdown
    type: mola::TestShutdownRequester
    execution_rate: 1000
    params: {}
  - name: fail_during_on_quit
    type: mola::TestLateOnQuitFailure
    execution_rate: 1000
    params: {}
)yaml");

  try
  {
    mola::MolaLauncherApp app;
    app.setup(config);
    app.spin();
  }
  catch (const std::exception& error)
  {
    const std::string message = error.what();
    if (message.find("late onQuit failure") != std::string::npos)
    {
      return 0;
    }
    std::cerr << "Unexpected exception: " << message << '\n';
    return 1;
  }

  std::cerr << "spin() returned without propagating the module exception\n";
  return 1;
}
