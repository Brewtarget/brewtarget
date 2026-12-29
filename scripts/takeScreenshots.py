#!/usr/bin/env python3
#-----------------------------------------------------------------------------------------------------------------------
# scripts/takeScreenshots.py is part of Brewtarget, and is copyright the following authors 2026:
#   • Matt Young <mfsy@yahoo.com>
#   • Rodrigo F Andreoli <rodrigoandriollo@gmail.com>
#
# Brewtarget is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
# version.
#
# Brewtarget is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <http://www.gnu.org/licenses/>.
#-----------------------------------------------------------------------------------------------------------------------
#
# Regenerates the screenshots for the user manual (in docs/manual/<language>/assets/screenshots) from a local build.
#
# Usage, from the top of the repository, after building with Meson:
#
#    scripts/takeScreenshots.py [--language <code>] [--output-dir <directory>] [build directory]
#
# This is also run as part of our automated builds (see .github/workflows/linux-ubuntu.yml), because it's a good test that
# the main window, the editors, etc all work.  In that case, we use --output-dir so that we don't change anything in the
# source tree.
#
# The language is a language code, eg fr for French or pt-BR for Brazilian Portuguese, and defaults to en (English).
# For a language other than English, the program runs with that language and locale (so, eg, French screenshots have
# French number and date formats), and the program must have a translation for it.
#
# The build directory defaults to mbuild.  The script does a staged install (`meson install --destdir`) of that build
# into a temporary directory, because the program finds its data files relative to where it is installed, and runs it
# from there with:
#    - a fresh, temporary user directory, so that it starts with just the default content, and your own data is never
#      touched;
#    - Qt's "offscreen" platform, so that no windows appear (and it works without a display, eg over ssh);
#    - double-size rendering, so the images are sharp in the PDF and on high-resolution screens;
#    - a fixed locale, so the numbers and dates come out the same wherever it is run.
#
# See src/ScreenshotTaker.cpp for what is in each screenshot.
#
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

def main() -> int:
   repo_dir = Path(__file__).resolve().parent.parent

   parser = argparse.ArgumentParser(description = "Regenerate the screenshots for the user manual")
   parser.add_argument("--language",
                       default = "en",
                       help = "language code to take the screenshots in, eg fr or pt-BR (default: en)")
   parser.add_argument("--output-dir",
                       help = "where to put the screenshots (default: docs/manual/<language>/assets/screenshots)")
   parser.add_argument("build_dir",
                       nargs = "?",
                       default = str(repo_dir / "mbuild"),
                       help = "Meson build directory (default: mbuild)")
   args = parser.parse_args()

   language = args.language.replace("_", "-")
   if language.lower() == "pt":
      language = "pt-BR"
   elif language.lower().startswith("pt-"):
      region = language.split("-", 1)[1].upper()
      language = "pt-BR" if region == "BR" else "pt-PT"
   build_dir = Path(args.build_dir)
   output_dir = (
      Path(args.output_dir).resolve() if args.output_dir else
      repo_dir / "docs/manual" / language / "assets/screenshots"
   )

   if not (build_dir / "build.ninja").is_file():
      print(
         f"{build_dir} is not a Meson build directory -- "
         "build with Meson first, or give the build directory as an argument",
         file=sys.stderr,
      )
      return 1

   with tempfile.TemporaryDirectory() as temp_dir:
      temp_dir = Path(temp_dir)
      stage_dir = temp_dir / "stage"
      user_dir = temp_dir / "userDir"
      user_dir.mkdir()

      print(f"Installing {build_dir} into {stage_dir}")
      subprocess.run(
         [
            "meson",
            "install",
            "-C", str(build_dir),
            "--destdir", str(stage_dir),
            "--quiet",
         ],
         check=True,
      )

      executable = next(
         (
            path
            for path in stage_dir.rglob("*")
            if path.is_file()
               and path.parent.name == "bin"
               and path.name in ("brewken", "brewtarget")
         ),
         None,
      )

      if executable is None:
         print(f"Cannot find the program in {stage_dir}", file=sys.stderr)
         return 1

      print(f"Running {executable}")

      env = os.environ.copy()
      env.update({
         "QT_QPA_PLATFORM": "offscreen",
         "QT_SCALE_FACTOR": "2",
         "LC_ALL": "C.UTF-8",
         "LANG": "C.UTF-8",
      })

      command = [
         str(executable),
         "--user-dir", str(user_dir),
         "--screenshots", str(output_dir),
      ]
      # English is what the program runs in by default (with the C.UTF-8 locale above), so we only need to say if we
      # want something else
      if language != "en":
         command += ["--screenshots-language", language]

      try:
         # The whole thing normally takes well under a minute, so, if we hit the timeout, the program is probably stuck (eg
         # waiting for someone to click OK on an unexpected dialog)
         subprocess.run(command, env=env, check=True, timeout=300)
      except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
         # We're about to delete user_dir, so show what's in the log
         for log_file in sorted(user_dir.rglob("*.log")):
            print(f"Last part of {log_file}:", file=sys.stderr)
            lines = log_file.read_text(encoding="utf-8", errors="replace").splitlines()
            print("\n".join(lines[-200:]), file=sys.stderr)
         print(f"Failed to take screenshots: {error}", file=sys.stderr)
         return 1

   print(f"Screenshots are in {output_dir}")
   return 0

if __name__ == "__main__":
   sys.exit(main())