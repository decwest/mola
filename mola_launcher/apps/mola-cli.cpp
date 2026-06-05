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
 * @file   mola-cli.cpp
 * @brief  main() for the mola-cli app, the CLI for mola-launcher
 * @author Jose Luis Blanco Claraco
 * @date   Nov 28, 2018
 */

#include <mola_kernel/pretty_print_exception.h>
#include <mola_launcher/MolaLauncherApp.h>
#include <mola_yaml/yaml_helpers.h>
#include <CLI/CLI.hpp>
#include <mrpt/core/exceptions.h>
#include <mrpt/rtti/CObject.h>
#include <mrpt/system/filesystem.h>

#include <csignal>
#include <iostream>
#include <string>

#if defined(WIN32)
#include <windows.h>
#endif

namespace
{
mola::MolaLauncherApp* theApp = nullptr;

void mola_signal_handler(int s)
{
  std::cerr << "Caught signal " << s << ". Shutting down...\n";
  if (theApp) theApp->shutdown();
}

void mola_install_signal_handler()
{
  struct sigaction sigIntHandler;
  sigIntHandler.sa_handler = &mola_signal_handler;
  sigemptyset(&sigIntHandler.sa_mask);
  sigIntHandler.sa_flags = 0;
  sigaction(SIGINT, &sigIntHandler, nullptr);
}

int mola_cli_launch_slam(
    const std::string& file_yml, const std::string& verbosity_level,
    bool enable_profiler, bool enable_profiler_whole,
    const std::optional<std::vector<std::string>>& rosArgs)
{
  using namespace std::string_literals;

  if (file_yml.empty())
  {
    std::cerr << "Error: mola-system.yaml is required to launch a SLAM system.\n";
    return 1;
  }

  mola::YAMLParseOptions po;

  if (rosArgs)
  {
    std::string strRosArgs = "[";
    for (const auto& s : *rosArgs) strRosArgs += " '"s + s + "', "s;
    strRosArgs += "]";
    po.variables["ROS_ARGS"] = strRosArgs;
  }

  auto cfg = mola::load_yaml_file(file_yml, po);

  mola::MolaLauncherApp app;
  theApp = &app;

  if (!verbosity_level.empty())
  {
    using vl     = mrpt::typemeta::TEnumType<mrpt::system::VerbosityLevel>;
    const auto v = vl::name2value(verbosity_level);
    app.setVerbosityLevel(v);
  }

  app.profiler_.enable(enable_profiler || enable_profiler_whole);
  app.profiler_.enableKeepWholeHistory(enable_profiler_whole);

  app.setup(cfg, mrpt::system::extractFileDirectory(file_yml));
  app.spin();

  return 0;
}

int mola_cli_rtti_list_all()
{
  mola::MolaLauncherApp app;
  theApp = &app;
  app.scanAndLoadLibraries();
  for (const auto& c : mrpt::rtti::getAllRegisteredClasses())
    std::cout << c->className << "\n";
  return 0;
}

int mola_cli_rtti_list_child(const std::string& parentName)
{
  mola::MolaLauncherApp app;
  theApp = &app;
  app.scanAndLoadLibraries();

  std::cout << "Listing children of class: " << parentName << "\n";
  const mrpt::rtti::TRuntimeClassId* id_parent = mrpt::rtti::findRegisteredClass(parentName);

  if (id_parent == nullptr)
    throw std::runtime_error(mrpt::format(
        "Cannot find any registered class named `%s`.\nTry using `mola-cli --rtti-list-all`",
        parentName.c_str()));

  for (const auto& c : mrpt::rtti::getAllRegisteredClassesChildrenOf(id_parent))
    std::cout << c->className << "\n";
  return 0;
}

int mola_cli_list_modules()
{
  mola::MolaLauncherApp app;
  theApp = &app;

  auto lst = app.getModuleLibPaths();
  std::cout << "MOLA_MODULES_LIB_PATH has " << lst.size() << " directories:\n";
  for (const auto& p : lst) std::cout << p << "\n";
  std::cout << "\n";

  app.scanAndLoadLibraries();

  auto mods = app.getLoadedModules();
  std::cout << "Loaded MOLA modules: " << mods.size() << "\n";
  for (const auto& p : mods) std::cout << p << "\n";
  std::cout << "\n";

  return 0;
}

int mola_cli_list_module_shared_dirs()
{
  mola::MolaLauncherApp app;
  theApp = &app;

  auto mod2path_lst = app.scanForModuleSharedDirectories();

  int longestName = 1;
  for (const auto& p : mod2path_lst) mrpt::keep_max<int>(longestName, p.first.size());

  for (const auto& p : mod2path_lst)
    std::cout << mrpt::format("%-*s : %s\n", longestName, p.first.c_str(), p.second.c_str());
  return 0;
}

}  // namespace

int main(int argc, char** argv)
{
  try
  {
    CLI::App app{"mola-cli"};

    std::string yaml_cfg;
    app.add_option("config", yaml_cfg, "Input YAML config file (*.yaml)");

    std::string verbosity_level;
    app.add_option("-v,--verbosity", verbosity_level,
                   "Verbosity level: ERROR|WARN|INFO|DEBUG (Default: INFO)");

    bool enable_profiler       = false;
    bool enable_profiler_whole = false;
    app.add_flag("-p,--profiler", enable_profiler,
                 "Enable time profiler by default in all modules");
    app.add_flag("--profiler-whole", enable_profiler_whole,
                 "Enable whole-history time profiler (debug use only)");

    bool rtti_list_all = false;
    app.add_flag("--rtti-list-all", rtti_list_all,
                 "Loads all MOLA modules, list all registered classes, and exits.");

    std::string rtti_list_children;
    app.add_option("--rtti-children-of", rtti_list_children,
                   "List all classes inheriting from the given one, and exits.");

    bool list_modules = false;
    app.add_flag("--list-modules", list_modules, "List all MOLA module libraries and exit.");

    bool list_module_shared_dirs = false;
    app.add_flag("--list-module-shared-dirs", list_module_shared_dirs,
                 "Find and list all MOLA module shared directories and exit.");

    // Handle ROS arguments before CLI11 parsing
    std::optional<std::vector<std::string>> rosArgs;
    std::vector<std::string>                otherArgs;
    for (int i = 0; i < argc; i++)
    {
      const auto sArg = std::string(argv[i]);
      if (sArg == "--ros-args" && !rosArgs) rosArgs.emplace();
      if (rosArgs)
        rosArgs->push_back(sArg);
      else
        otherArgs.push_back(sArg);
    }
    if (rosArgs && rosArgs->empty()) rosArgs.reset();

    std::vector<const char*> argvBis;
    for (const auto& s : otherArgs) argvBis.push_back(s.c_str());
    const int argcBis = static_cast<int>(argvBis.size());

    CLI11_PARSE(app, argcBis, const_cast<char**>(argvBis.data()));

    mola_install_signal_handler();

    if (rtti_list_all) return mola_cli_rtti_list_all();

    if (!rtti_list_children.empty()) return mola_cli_rtti_list_child(rtti_list_children);

    if (list_modules) return mola_cli_list_modules();

    if (list_module_shared_dirs) return mola_cli_list_module_shared_dirs();

    return mola_cli_launch_slam(yaml_cfg, verbosity_level, enable_profiler,
                                enable_profiler_whole, rosArgs);
  }
  catch (std::exception& e)
  {
    mola::pretty_print_exception(e, "[mola-cli] Exit due to exception:");
    return 1;
  }
}
