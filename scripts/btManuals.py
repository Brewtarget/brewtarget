#-----------------------------------------------------------------------------------------------------------------------
# scripts/btManuals.py is part of Brewtarget, and is copyright the following authors 2027:
#   • Matt Young <mfsy@yahoo.com>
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

#-----------------------------------------------------------------------------------------------------------------------
# Python built-in modules we use
#-----------------------------------------------------------------------------------------------------------------------
import os
import re
import shutil
import subprocess
import sys

#-----------------------------------------------------------------------------------------------------------------------
# Our own modules
#-----------------------------------------------------------------------------------------------------------------------
import btExecute
import btFileSystem
import btLogger

#-----------------------------------------------------------------------------------------------------------------------
# English is the "gold standard" that the other manuals are translated from.  It goes at the top level of the output.
#-----------------------------------------------------------------------------------------------------------------------
mainLanguage = 'en'

#-----------------------------------------------------------------------------------------------------------------------
# The PDF for most languages is called, eg, Brewken-manual-pt-BR.pdf.  These are the exceptions.
#
# NB: These names are part of the URLs of the online manual, so changing them will break any links to the PDFs.
#-----------------------------------------------------------------------------------------------------------------------
pdfNameSuffixes = {
   'en' : 'manual',
   'fr' : 'manuel',
}

#-----------------------------------------------------------------------------------------------------------------------
# Returns the full path of an external tool, or stops the script if it is not installed
#
# We need the full path, rather than just the name, because, on Windows, the Asciidoctor commands are .bat files, which
# subprocess.run() does not find from their name alone.
#-----------------------------------------------------------------------------------------------------------------------
def findTool(toolName):
   exe_tool = shutil.which(toolName)
   if exe_tool is None:
      btLogger.log.critical(
         'Cannot find ' + toolName + '.  Please run "./bt setup manuals" (or "./bt setup all") to install it.'
      )
      sys.exit(1)
   return exe_tool

#-----------------------------------------------------------------------------------------------------------------------
# Returns the version number of the software, eg '5.5.0'
#
# We read this direct from meson.build, rather than from the config.toml file that Meson generates, so that we don't
# need Meson to be installed, or the build directory to be set up, just to generate the manuals.
#-----------------------------------------------------------------------------------------------------------------------
def getVersion():
   mesonBuildFile = btFileSystem.dir_base.joinpath('meson.build')
   match = re.search(r"^ *version *: *'([0-9.]+)'", mesonBuildFile.read_text(encoding = 'utf-8'), flags = re.MULTILINE)
   if match is None:
      btLogger.log.critical('Could not find version in ' + mesonBuildFile.as_posix())
      sys.exit(1)
   return match.group(1)

#-----------------------------------------------------------------------------------------------------------------------
# Returns the languages that we have manuals for, with the main one first.  Each language has its own subdirectory of
# docs/manual, whose name is the language code, and whose top-level file is book.adoc.
#-----------------------------------------------------------------------------------------------------------------------
def getLanguages():
   languages = sorted(bookFile.parent.name for bookFile in btFileSystem.dir_manualSource.glob('*/book.adoc'))
   if mainLanguage not in languages:
      btLogger.log.critical('No ' + mainLanguage + ' manual found in ' + btFileSystem.dir_manualSource.as_posix())
      sys.exit(1)
   languages.remove(mainLanguage)
   return [mainLanguage] + languages

#-----------------------------------------------------------------------------------------------------------------------
# ./bt manuals
#
# Generates the HTML and PDF versions of the user manual, in all the languages we have it in.
#
# The output directory is laid out as the online manual, so .github/workflows/manual.yml just has to publish it:
#
#    mbuild/manuals/
#    ├── index.html                     English manual
#    ├── Brewken-manual.pdf
#    ├── assets/                        Images for English manual
#    ├── fr/
#    │   ├── index.html                 French manual
#    │   ├── Brewken-manuel.pdf
#    │   └── assets/
#    └── pt-BR/                         ...and similarly for other languages
#
# This is separate from the PDFs that ship with the software, which are generated by the normal Meson build -- see
# meson.build.
#-----------------------------------------------------------------------------------------------------------------------
def doManuals(projectName, capitalisedProjectName, projectUrl):
   exe_asciidoctor    = findTool('asciidoctor')
   exe_asciidoctorPdf = findTool('asciidoctor-pdf')

   version = getVersion()
   languages = getLanguages()
   btLogger.log.info(
      'Generating manuals for ' + capitalisedProjectName + ' ' + version + ' in: ' + ', '.join(languages)
   )

   #
   # Start with an empty directory, so that we don't keep old files -- eg images that the manual no longer uses.
   #
   # Note that we don't mind whether the Meson build directory has been set up.  If it hasn't, then we'll create the
   # directory here, and Meson is happy to use it later.
   #
   if btFileSystem.dir_manuals.is_dir():
      btLogger.log.info('Removing existing ' + btFileSystem.dir_manuals.as_posix() + ' directory tree')
      shutil.rmtree(btFileSystem.dir_manuals)
   os.makedirs(btFileSystem.dir_manuals)

   #
   # These override the defaults at the top of each book.adoc.  They need to match what we set in meson.build.
   #
   # Treating warnings as errors means we find out about, eg, broken cross-references and missing images.
   #
   logoFile = btFileSystem.dir_base.joinpath('images', projectName + '.svg')
   commonOptions = [
      '--attribute', 'app-name='       + capitalisedProjectName,
      '--attribute', 'app-version='    + version,
      '--attribute', 'app-github-url=' + projectUrl.rstrip('/'),
      '--attribute', 'app-logo='       + logoFile.as_posix(),
      '--failure-level', 'WARN',
   ]

   generatedFiles = []
   for language in languages:
      dir_source = btFileSystem.dir_manualSource.joinpath(language)
      dir_output = btFileSystem.dir_manuals
      if language != mainLanguage:
         dir_output = dir_output.joinpath(language)
      os.makedirs(dir_output, exist_ok = True)

      bookFile = dir_source.joinpath('book.adoc')
      htmlFile = dir_output.joinpath('index.html')
      pdfFile  = dir_output.joinpath(
         capitalisedProjectName + '-' + pdfNameSuffixes.get(language, 'manual-' + language) + '.pdf'
      )

      #
      # Setting manual-pdf-name makes the HTML version link to the PDF and to the manuals in other languages
      #
      btLogger.log.info('Generating ' + htmlFile.as_posix())
      btExecute.abortOnRunFail(
         subprocess.run([exe_asciidoctor] + commonOptions +
                        ['--attribute', 'manual-pdf-name=' + pdfFile.name,
                         '--out-file', htmlFile.as_posix(),
                         bookFile.as_posix()])
      )
      # The HTML version needs the images alongside it.  (They are embedded in the PDF version.)
      shutil.copytree(dir_source.joinpath('assets'), dir_output.joinpath('assets'))

      btLogger.log.info('Generating ' + pdfFile.as_posix())
      btExecute.abortOnRunFail(
         subprocess.run([exe_asciidoctorPdf] + commonOptions +
                        ['--out-file', pdfFile.as_posix(),
                         bookFile.as_posix()])
      )
      generatedFiles += [htmlFile, pdfFile]

   print()
   print('⭐ Manuals complete ⭐')
   print('See:')
   for generatedFile in generatedFiles:
      print('   ' + generatedFile.as_posix())
   return
