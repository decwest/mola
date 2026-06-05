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
 * @file   mola-yaml-parser.cpp
 * @brief  main() for mola-yaml-parser: parses YAML files with MOLA extensions
 * @author Jose Luis Blanco Claraco
 * @date   Sep 9, 2019
 */

#include <mola_kernel/pretty_print_exception.h>
#include <mola_yaml/yaml_helpers.h>
#include <mrpt/containers/yaml.h>
#include <mrpt/core/exceptions.h>
#include <mrpt/system/filesystem.h>

#include <CLI/CLI.hpp>
#include <iostream>

int main(int argc, char** argv)
{
  try
  {
    CLI::App app{"mola-yaml-parser"};

    std::string inputFile;
    app.add_option("YAML_file", inputFile, "Input YAML file (required) (*.yml)")->required();

    bool noIncludes = false, noCmdRuns = false, noEnvVars = false;
    app.add_flag("--no-includes", noIncludes, "Disables solving YAML `$include{}`s");
    app.add_flag("--no-cmd-runs", noCmdRuns, "Disables solving YAML `$(cmd)`s");
    app.add_flag("--no-env-vars", noEnvVars, "Disables solving YAML `${xxx}`s");

    CLI11_PARSE(app, argc, argv);

    mola::YAMLParseOptions options;
    if (noIncludes) options.doIncludes = false;
    if (noCmdRuns) options.doCmdRuns = false;
    if (noEnvVars) options.doEnvVars = false;

    auto d = mola::load_yaml_file(inputFile);

    d.printAsYAML(std::cout);
    std::cout << "\n";

    return 0;
  }
  catch (std::exception& e)
  {
    mola::pretty_print_exception(e, "[mola-yaml-parser] Exit due to exception:");

    return 1;
  }
}
