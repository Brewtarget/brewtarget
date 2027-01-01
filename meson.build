#-----------------------------------------------------------------------------------------------------------------------
# meson.build is part of Brewtarget, and is copyright the following authors 2022-2027:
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

#-----------------------------------------------------------------------------------------------------------------------
#
# NB: This is now the primary way of building and packaging the software.  You can also still CMake to compile the
#     product and install it locally, but we no longer support using CMake to do packaging.
#
# STEP 1: Ensure Python is installed:
# -----------------------------------
# On Ubuntu and other Debian-based versions of Linux:
#    sudo apt install python3
#
# On Windows, in the 32-bit MSYS2 (https://www.msys2.org/) environment:
#    pacman -S --needed mingw-w64-i686-python
#    pacman -S --needed mingw-w64-i686-python-pip
# On Windows, in the 64-bit MSYS2 environment you would do the following HOWEVER NB WE HAVE NOT GOT PACKAGING WORKING
# FOR 64-BIT BUILDS YET SO THIS IS NOT SUPPORTED AND MAY REQUIRE CHANGES TO THE bt SCRIPT:
#    pacman -S --needed mingw-w64-x86_64-python
#    pacman -S --needed mingw-w64-x86_64-python-pip
#
# On a Mac with homebrew (https://brew.sh/) installed
#    brew install python@3.11
#
#
# STEP 2 (WINDOWS ONLY): Extra set-up
# -----------------------------------
# On Windows, there are a couple of extra things we need to do before running the bt script:
#
#  - For historical reasons, Linux and other platforms need to run both Python v2 (still used by some bits of
#    system) and Python v3 (eg that you installed yourself) so there are usually two corresponding Python
#    executables, python2 and python3.  On Windows there is only whatever Python you installed and it's called
#    python.exe.  To keep the shebang in the bt script working, we just make a softlink to python called python3.
#
#  - Getting Unicode input/output to work is fun.  We should already have a Unicode locale, but it seems we also
#    need to set PYTHONIOENCODING (see https://docs.python.org/3/using/cmdline.html#envvar-PYTHONIOENCODING, even
#    though it seems to imply you don't need to set it on recent versions of Python).
#
#  - The version of Pip we install above does not put it in the "right" place.  Specifically it will not be in the
#    PATH when we run bt.  The following seems to be the least hacky way around this:
#       curl https://bootstrap.pypa.io/get-pip.py -o get-pip.py
#       python get-pip.py
#       python -m pip install -U --force-reinstall pip
#    See https://stackoverflow.com/questions/48087004/installing-pip-on-msys for more discussion on this.
#
# TLDR: Here's what you need to run in the MSYS2 Mintty terminal:
#    if [[ ! -f $(dirname $(which python))/python3 ]]; then ln -s $(which python) $(dirname $(which python))/python3; fi
#    export PYTHONIOENCODING=utf8
#    curl https://bootstrap.pypa.io/get-pip.py -o get-pip.py
#    python get-pip.py
#    python -m pip install -U --force-reinstall pip
#
#
# STEP 3: Automatically install other dependencies and set up the Meson build:
# ----------------------------------------------------------------------------
# Then everything else can be installed by running:
#    ./bt setup all
#
# This will also set up the Meson build.  Amongst other things, this creates the 'mbuild' directory tree for the Meson
# build (so no clashes with a CMake build in the 'build' directory tree).
#
# Alternatively, if you decided to install all the dependencies manually, or if you need to reset the build directory
# after it got in a bad state, you can run:
#    ./bt setup
#
#
# STEP 4: Compile, test, install:
# -------------------------------
# Everything else is done from the 'mbuild' directory, so start with:
#    cd mbuild
#
# To compile:
#    meson compile
# Alternatively, to get more detailed output:
#    meson compile --verbose
#
# To run unit tests:
#    meson test
#
# Then to install:
#    meson install
# Or, on Linux, you can do:
#    sudo meson install
# which avoids the pop-up window
#
# Note that, on Linux, using `sudo meson install` sometimes creates problems with file permissions - eg
# mbuild/meson-logs/install-log.txt ends up being writable only by root and that results in an error when you run
# `bt package`, but this should be fixed in Meson 1.1.0.
#
# To build source packages (in the meson-dist subdirectory of the build directory):
#    meson dist
# This will build a .tar.xz file and create a corresponding .tar.xz.sha256sum file for it.
#
# STEP 5 (OPTIONAL): Build code documentation
# -------------------------------------------
# To build Doxygen-generated HTML code documentation (from the comments in the source files) to the mbuild/docs
# directory, use:
#    meson compile docs
# Then open the file mbuild/docs/html/index.html in a web browser.
#
# NOTE that as, at 2023-08-05, there are quite a lot of things that Doxygen is unable to parse in the code, which means
#      the generated documentation, whilst extensive, is missing quite a few classes (even though they have Doxygen
#      comments).  It would be good to fix this, but I fear it is not trivial... :-/
#
# STEP 6 (OPTIONAL): Build distributable packages
# -----------------------------------------------
# To build binary packages:
#    ../bt package             ⭐⭐⭐ This is the bit that is not yet working on all platforms ⭐⭐⭐
#
#
# Finally, note that if you want to add new build targets or change the names of existing targets, you have to run the
# following command from the same directory as this file:
#   meson --reconfigure mbuild
# See https://stackoverflow.com/questions/63329923/how-to-make-meson-scan-for-new-target for more on this.
# Alternatively, you can run 'bt setup' again.
#
#-----------------------------------------------------------------------------------------------------------------------


#=======================================================================================================================
#================================================== Project Settings ===================================================
#=======================================================================================================================
#
# We'll get an error if 'project' isn't the first call in this file
#
# Note that we need:
#   - Meson 0.56.0 or newer to use Meson's 'substring' call.
#   - Meson 0.59.0 or newer to use qt.compile_resources, qt.compile_ui and qt.compile_moc
#   - Meson 0.60.0 or newer to use + to append items to lists (aka 'list.<plus>' feature -- at least that's what the
#     warning message says if you've specified a lower minimum version of Meson)
#   - Meson 0.62.0 or newer for dep 'dl' custom lookup
#   - Meson 0.63.0 or newer to correctly locate versions of Qt >= 6.1 -- see https://mesonbuild.com/Qt6-module.html
#
# NB: Per https://mesonbuild.com/Reference-manual_functions.html#project the default_options settings "are only used
#     when running Meson for the first time"!  So if you change any of the default_options settings you *MUST* delete
#     the entire build directory and run
#        meson setup <build dir name>
#     again to recreate the build directory and all its contained config.  Eg, if you are in the mbuild directory, you
#     need to run:
#        cd ..
#        rm -r mbuild
#        meson setup mbuild
#        cd mbuild
#        meson compile
#     Otherwise, as explained at
#     https://mesonbuild.com/FAQ.html#why-are-changes-to-default-project-options-ignored, your changes WILL HAVE NO
#     EFFECT.  TLDR this is because you can change all the settings via the command line and it would be hard to keep
#     track of where a setting had last been modified, so the default_options are only ever read once.
#        See also https://github.com/mesonbuild/meson/issues/2193 for further discussion about this.
#
# Default options (mostly ultimately controlling compiler settings):
#
#   - cpp_std         We need C++23 for std::ranges::zip_view, C++20 for std::map::contains(), C++17 or later for nested
#                     namespaces and structured bindings, and C++11 or later for lambdas.
#
#   - warning_level   3 is the highest level ie warns about the most things.  For gcc it translates to
#                        -Wall -Winvalid-pch -Wextra -Wpedantic
#                     (Prior to Meson 1.0.0, it also included -Wnon-virtual-dtor, but this was removed because "GCC devs
#                     think it's a bad idea to force projects to use it [and] it belongs in -Weffc++ rather than being
#                     lumped in with -Wall.)
#
#   - prefer_static   We want to try static linking before shared linking because it makes packaging a lot easier on
#                     Windows and Mac.   NB: This requires meson 0.63.0 or newer.  HOWEVER we don't set this here
#                     because we don't want static linking on Linux.  (In particular it creates problems with the
#                     OpenSSL library on Ubuntu 26.04.)  So we set this option in buildTool.py
#
#   - buildtype   For the moment at least, I'm not making a distinction between debug and release builds.  Unless we
#                 find some compelling performance etc reason to do otherwise, my instinct is to have as much diagnostic
#                 information in the build in "release" as we would in "development/debug", on the grounds that it can
#                 only help if an end user hits a core-dumping bug.
#                    Meson encourages you to use either the buildtype option or the debug and optimization options
#                 rather than setting compiler options directly.  However, this does not give us as much control as we
#                 would like over compiler flags.  Eg switching 'debug' to 'true' turns on the '-g' flag (equivalent to
#                 '-g2') on GCC, but there isn't a way via the meson  options to set '-g3' for GCC.  So, we set
#                 'buildtype=plain' and manage compiler flags directly.
#
#
project('brewtarget', 'cpp',
        version: '5.5.0',
        license: 'GPL-3.0-or-later',
        meson_version: '>=0.63.0',
        default_options : ['cpp_std=c++23',
                           'warning_level=3',
                           'buildtype=plain'])

#
# Although Meson itself is written in Python, Meson build files uses a slightly different syntax and have less
# functionality than Python.  See
# https://mesonbuild.com/FAQ.html#why-is-meson-not-just-a-python-module-so-i-could-code-my-build-setup-in-python and
# links therefrom for the rationale for avoiding being a full programming language.
#
# Besides some (sometimes annoying) variations in syntax, this also means that you sometimes have to do things in a
# slightly more cumbersome way than you would in a Python script.  Eg here, in regular Python, we would write:
#    capitalisedProjectName = projectName.capitalize()
# But meson.project_name() returns a Meson String, not a Python String, so there's a bit more work to do to get the same
# result.
#
projectName = meson.project_name().to_lower()
capitalisedProjectName = projectName.substring(0, 1).to_upper() + projectName.substring(1)
#
# We use the domain not just for the website URL but also the application ID.  The latter needs to be the reverse of the
# former, hence all the messing around with arrays here.
#
domain = 'brewtarget.beer'
domainLabels = domain.split('.')
#
# From Meson 1.10.0 we will be able to reverse an array simply by writing:
#    applicationLabels = domainLabels.slice(step : -1)
#
# In the meantime, what we do here works as long as domainLabels always has length 2!
#
applicationLabels = [domainLabels[1], domainLabels[0]]
reverseDomain = '.'.join(applicationLabels)
applicationId = reverseDomain + '.' + capitalisedProjectName
#
# Meson writes out a lot of useful info straight away, eg:
#
#    The Meson build system
#    Version: 1.0.1
#    Source dir: /home/runner/work/brewtarget/brewtarget
#    Build dir: /home/runner/work/brewtarget/brewtarget/mbuild
#    Build type: native build
#    Project name: brewtarget
#    Project version: 3.0.7
#    C++ compiler for the host machine: c++ (gcc 9.4.0 "c++ (Ubuntu 9.4.0-1ubuntu1~20.04.1) 9.4.0")
#    C++ linker for the host machine: c++ ld.bfd 2.34
#    Host machine cpu family: x86_64
#    Host machine cpu: x86_64
#
# You can get this info inside the script too:
#
#    Version:                           = meson.version()
#    Source dir:                        = meson.project_source_root()
#    Build dir:                         = meson.project_build_root()
#    Build type:                        ≈ meson.can_run_host_binaries()
#    Project name:                      = meson.project_name()
#    Project version:                   = meson.project_version()
#    C++ compiler for the host machine: = compiler.get_id() and related commands
#    C++ linker for the host machine:   = compiler.get_linker_id() and related commands
#    Host machine cpu family:           = build_machine.cpu_family()
#    Host machine cpu:                  = build_machine.cpu()
#
message('⭐ Building', projectName, '(', applicationId, ') version', meson.project_version(), 'for',
        host_machine.system(), 'on', build_machine.system(), '⭐')
message('Build  root:', meson.global_build_root())
message('Source root:', meson.global_source_root())
compiler = meson.get_compiler('cpp')

#
# We need two versions of the main executable name because they are different on Windows:
#
#    mainExecutableTargetName = "target" name _without_ the '.exe' suffix, which we pass to the executable() command.
#                               On Windows, Meson will always add its own '.exe' suffix and we don't want to end up
#                               with '.exe.exe' as the suffix!
#
#    mainExecutableTargetName = The actual name of the file, including the '.exe' suffix.  We export this as
#                               CONFIG_EXECUTABLE_NAME for anywhere else that needs it (currently only the NSIS
#                               packaging scripts on Windows)
#
# (We could also obtain mainExecutableTargetName via the full_path() method on the return object from the executable()
# command, but we'd have to strip off the path.)
#
# The default (on Windows and Linux) is to use Unix-style executable names, ie all lower case
#
mainExecutableTargetName = projectName
if host_machine.system() == 'darwin'
   # On Mac we don't need a suffix but have always capitalised the executable name because "Don't question the APPLE".
   mainExecutableTargetName = capitalisedProjectName
endif
if host_machine.system() == 'windows'
   mainExecutableFileName = mainExecutableTargetName + '.exe'
else
   mainExecutableFileName = mainExecutableTargetName
endif

testRunnerTargetName = mainExecutableTargetName + '_tests'

#=======================================================================================================================
#==================================================== Meson modules ====================================================
#=======================================================================================================================
# Import the Qt tools.  See https://mesonbuild.com/Qt6-module.html
qt = import('qt6')
# File System module - see https://mesonbuild.com/Fs-module.html
fs = import('fs')

#=======================================================================================================================
#==================================================== Build options ====================================================
#=======================================================================================================================
prefix = get_option('prefix')

#=======================================================================================================================
#========================================= Compiler-specific settings & flags ==========================================
#=======================================================================================================================
if compiler.get_id() == 'gcc'
   #
   # -g3   should give even more debugging information than -g (which is equivalent to -g2)
   #
   # -O2   is hopefully a sensible optimisation level.  It means "GCC performs nearly all supported optimizations that do
   #       not involve a space-speed tradeoff. As compared to -O, this option increases both compilation time and the
   #       performance of the generated code."
   #
   # -z noexecstack  Is, in theory at least, to ensure/assert we do not have an executable stack.  This is partly as a
   #                 good thing in itself, and partly because, by default, rpmlint with throw a
   #                 missing-PT_GNU_STACK-section error if we don't.
   #                    In theory, the compiler should work out automatically whether we need an executable stack,
   #                 decide the answer is "No" and pass all the right options to the linker.   In practice, it seems
   #                 this doesn't happen for reasons I have, as yet, to discover.
   #                    So, we attempt to assert manually that the stack should not be executable.  The "-z noexecstack"
   #                 should get passed through by gcc the linker (see
   #                 https://gcc.gnu.org/onlinedocs/gcc/Link-Options.html#Link-Options) and the GNU linker
   #                 (https://sourceware.org/binutils/docs/ld/Options.html) should recognise "-z noexecstack" as "Marks
   #                 the object as not requiring executable stack".
   #                    However, even this is not sufficient(!).  So, for the moment, we suppress the rpmlint error (see
   #                 packaging/rpmLintFilters.toml).
   #
   # -fconcepts  Is needed on older versions of GCC to enable C++20 concepts (because specifying C++20 was not enough
   #             for some reason).
   #
   # -fconcepts-diagnostics-depth  This needs to be set to 2 or higher to give more detailed diagnostics if there is a
   #                               compile-time error (eg from `static_assert(std::random_access_iterator<iterator>)`).
   #
   # The following are, according to some comments at
   # https://stackoverflow.com/questions/52583544/boost-stack-trace-not-showing-function-names-and-line-numbers, needed
   # for Boost stacktrace to work properly:
   #    -no-pie
   #    -fno-pie
   #    -rdynamic
   #
   # HOWEVER, there are a couple of gotchas:
   #    - For some reason, gcc on Windows does not accept -rdynamic -- so we only set this on Linux
   #    - On Linux, executables in Debian packages are supposed to be compiled as position-independent code, otherwise
   #      we'll get a 'hardening-no-pie' Lintian warning -- so we only set no-pie options on Windows
   #
   # NOTE that add_global_arguments() must be called before any build target is declared, otherwise we'll get an error.
   #
   add_global_arguments(['-g3',
                         '-O2',
                         '-z', 'noexecstack', # NB Not '-z noexecstack' as otherwise will be passed to gcc in quotes!
                         '-fconcepts',
                         '-fconcepts-diagnostics-depth=2'
                        ], language : 'cpp')
   if host_machine.system() == 'windows'
      add_global_arguments     (['-no-pie', '-fno-pie'], language : 'cpp')
      if compiler.get_linker_id() == 'ld.bfd'
         #
         # GNU Linker
         #
         # See https://gcc.gnu.org/onlinedocs/gcc/Link-Options.html for options
         #
         add_global_link_arguments(['-no-pie',
                                    '-fno-pie'], language : 'cpp')
      endif
   else
      add_global_arguments     (['-pie', '-fpie'], language : 'cpp')
      add_global_link_arguments(['-pie', '-fpie'], language : 'cpp')
      add_global_arguments     ('-rdynamic', language : 'cpp')
      add_global_link_arguments('-rdynamic', language : 'cpp')
   endif
endif

#
# On x86-64, we want to be explicit that we are building for the baseline instruction set (ie the original AMD64 spec,
# sometimes called x86-64-v1), so that the resulting binaries run on older CPUs.  Otherwise, we are at the mercy of
# whatever the compiler's default target is on the build machine.  Eg, the GitHub ubuntu-26.04 runner image is an
# amd64v3 install whose toolchain targets x86-64-v3 (AVX2, BMI2, FMA, etc), and binaries built there fail on
# pre-Haswell CPUs with "CPU ISA level is lower than required".  See https://github.com/Brewtarget/brewtarget/issues/1179
#
# We need the flags at link time as well as compile time because, with LTO, code generation happens at the link step.
#
# Note that this does not protect against pre-compiled objects that we link in from the build system (eg static
# libraries or C runtime objects) having been built for a higher ISA level, which is why we also check the packaged
# binaries in CI.
#
if host_machine.cpu_family() == 'x86_64' and compiler.get_id() in ['gcc', 'clang']
   add_global_arguments     (['-march=x86-64', '-mtune=generic'], language : 'cpp')
   add_global_link_arguments(['-march=x86-64', '-mtune=generic'], language : 'cpp')
endif

if host_machine.system() == 'darwin'
   # As explained at https://stackoverflow.com/questions/5582211/what-does-define-gnu-source-imply, defining _GNU_SOURCE
   # gives access to various non-standard GNU/Linux extension functions and changes the behaviour of some POSIX
   # functions.
   #
   # This is needed for Boost stacktrace on Mac
   add_project_arguments('-D_GNU_SOURCE', language : 'cpp')
endif

#=======================================================================================================================
#============================================== Frameworks and Libraries ===============================================
#=======================================================================================================================
#
# It would be neat within the build system to automate the _installation_ and upgrade of libraries and frameworks on
# which we depend.  However, I have yet to find a universal pain-free solution.
#
# Meson has its own dependency management system, Wrap, but the list of pre-provided projects at
# https://mesonbuild.com/Wrapdb-projects.html does not include all the libraries/frameworks we need (eg Qt, Boost).
#
# You can bridge out to other systems such as Conan or vcpkg, but it's a bit clunky.
#
# So, for now at least, we manage dependency installation in the `bt` Python script.
#
# Although we request static libraries in a lot of places, we don't always get them, so we assume we need to deal with
# shared libraries (aka DLLs on Windows).
#
# Aside from ensuring all dependencies are present on the build machine, we also have to worry about run-time
# dependencies for packaging.  In particular, on Windows and Mac, because there is not built-in default package manager,
# we typically need to include in our package all the non-system shared libraries on which it depends.  For the Qt
# libraries, there are handy tools `windeployqt` and `macdeployqt` that do most of the necessary work.  However, these
# tools do not (reliably) detect other shared libraries on which we depend.  The paths of these shared libraries should
# be knowable during compilation (or more specifically linking).  We want to get the paths during the build so that we
# can export them for use in the packaging step (which is done outside of Meson by the "build tool" bt Python script.
#
# Finding out how to get shared library paths information was, err, fun because it's not very well documented.
# Eventually, I realised that you can look in meson-private/cmake_XercesC/cmake_trace.txt,
# meson-private/cmake_XalanC/cmake_trace.txt and so on to see what information Meson got back from CMake and thus know
# which CMake variables are exposed via the get_variable() call.
#
sharedLibraryPaths = []

#========================================================= Qt ==========================================================
# We need not just the "core" bit of Qt but various "optional" elements.
#
# We try to keep the minimum Qt version we need as low as we can.
#
# Note that if you change the minimum Qt version, you need to make corresponding changes to the .github/workflows/*.yml
# files so that GitHub uses the appropriate version of Qt for the automated builds.
#
# Qt 6.4.2 is the maximum available in Ubuntu 24.04 (Noble), which is the oldest version of Ubuntu we support.
#
minVersionOfQt = '>=6.4.2'
# Tell meson which Qt modules we need
qtCommonDependencies = dependency('qt6',
                                  version : minVersionOfQt,
                                  modules : ['Core',
                                             'Gui',          # Needed for QColor on Mac?
                                             'Multimedia',
                                             'Network',
                                             'PrintSupport',
                                             'Sql',
                                             'Svg',          # Needed to make the deploy scripts pick up the svg plugins
                                             'Widgets',
                                             'Xml'],         # TBD: Not sure we need this any more
                                  include_type : 'system',
                                  static : true)
# The Qt Gui module is only needed for the main program.  (We don't want the tests to try to load it or it could barf
# in a GitHub action that does not have a display running.)
qtMainExeDependencies = dependency('qt6', version : minVersionOfQt, modules: ['Gui'])
# The Qt Test module is only needed for the unit tests
qtTestRunnerDependencies = dependency('qt6', version : minVersionOfQt, modules: ['Test'])

#===================================================== Find Boost ======================================================
# Boost is a collection of separate libraries, some, but not all, of which are header-only.  We only specify the Boost
# libraries that we actually use.
#
# On Linux, there are cases where we need a more recent version of a Boost library than is readily-available in system-
# supplied packages.  I haven't found a slick way to solve this in CMake, though https://github.com/Orphis/boost-cmake
# looks promising.  (For header-only Boost libraries, you might think it would be relatively painless to pull them in
# from where they are hosted on GitHub (see https://github.com/boostorg), but this is not the case.  AFAICT you can't
# easily pull a specific release, and just pulling master doesn't guarantee that everything compiles.)  So, anyway, on
# Debian-based distros of Linux, such as Ubuntu, you need to do the following to install Boost 1.79 in place of whatever
# (if anything) is already installed:
#
#    $ sudo apt remove boost-all-dev
#    $ cd ~
#    $ mkdir boost-tmp
#    $ cd boost-tmp
#    $ wget https://boostorg.jfrog.io/artifactory/main/release/1.79.0/source/boost_1_79_0.tar.bz2
#    $ tar --bzip2 -xf boost_1_79_0.tar.bz2
#    $ cd boost_1_79_0
#    $ ./bootstrap.sh --prefix=/usr
#    $ sudo ./b2 install
#    $ cd ../..
#    $ sudo rm -rf boost-tmp
#
# (Obviously if you want to make the necessary change to install an even more recent version than Boost 1.79 then that
# should be fine.)
#
# We do the same in .github/workflows/linux-ubuntu.yml to make GitHub automated builds work.
#
# Note that this means we want to _statically_ link Boost rather than force end users to have to do all the palava above
#
#    ************************
#    *** Boost Stacktrace ***
#    ************************
#
#    We use this for diagnostics.  In certain error cases it's very helpful to be able to log the call stack.
#
#    On Windows, using MSYS2, the mingw-w64-boost packages do not include libboost_stacktrace_backtrace, but
#    https://www.boost.org/doc/libs/1_76_0/doc/html/stacktrace/configuration_and_build.html suggests it is not required
#    (because on Windows, if you have libbacktrace installed, you can set BOOST_STACKTRACE_USE_BACKTRACE in header-only
#    mode).
#
#    .:TODO:. Not sure how to get libboost_stacktrace_backtrace installed on Mac.  It doesn't seem to be findable by
#    CMake after installing Boost via Homebrew (https://brew.sh/).  For the moment, skip trying to use
#    libboost_stacktrace_backtrace on Mac
#
#    .:TODO:. So far don't have stacktraces working properly on Windows (everything shows as register_frame_ctor), so
#    that needs some more investigation.  (It could be that it's a bug in Boost, at least according to
#    https://stackoverflow.com/questions/54333608/boost-stacktrace-not-demangling-names-when-cross-compiled)
#
#    ******************
#    *** Boost JSON ***
#    ******************
#
#    Boost JSON is an (optionally) header-only library that was introduced in Boost 1.75 in December 2020.  One of the
#    features we use, JSON pointers (the equivalent of XML's XPaths) was only introduced in Boost 1.79.  As of March
#    2022, Ubunutu 20.04 LTS only has packages for Boost 1.71 from August 2019, hence the need to manually install a
#    newer Boost.
#
#    ******************
#    *** Boost.Core ***
#    ******************
#
#    Boost.Core, part of collection of the Boost C++ Libraries, is a collection of core utilities used by other Boost
#    libraries.  Boost JSON needs a more recent version than 1.71.
#
#    *******************************
#    *** Boost.NumericConversion ***
#    *******************************
#
#    The Boost Numeric Conversion header-only library is useful, eg, for converting between floating point and integer
#    types (where you have to handle the case that one type can hold larger numbers than the other).
#
# For Boost, per https://mesonbuild.com/Dependencies.html#boost, we only need to supply module names for libraries we
# need to link against.  For the header-only Boost libraries, the 'boost' dependency suffices.
boostModules = []
if host_machine.system() == 'linux'
   boostModules += 'stacktrace_backtrace'
   add_global_arguments('-DBOOST_STACKTRACE_LINK', language : 'cpp')
   add_global_arguments('-DBOOST_STACKTRACE_USE_BACKTRACE', language : 'cpp')
endif
#
# Newer versions of Boost.JSON use Boost.Charconv for serialising floating-point numbers.  Unlike Boost.JSON,
# Boost.Charconv is not header-only, so, even though we use Boost.JSON in header-only mode (via the include of
# boost/json/src.hpp in main.cpp and TestMain.cpp), we then need to link against libboost_charconv.  Boost.Charconv was
# introduced in Boost 1.85.0 (see https://www.boost.org/releases/1.85.0/).  Boost.JSON started using it a bit later, but
# it does no harm to link against it when it's not needed, so we just ask for it whenever it's available.
#
# Since we need to know the Boost version before we can decide which modules to ask for, we have to look up Boost
# twice.  The first lookup is just to get the version.
#
if dependency('boost', version : '>=1.79.0', static : true).version().version_compare('>=1.85.0')
   boostModules += 'charconv'
endif
boostDependency = dependency('boost',
                             version : '>=1.79.0',
                             modules : boostModules,
                             static : true)
message('Boost:', boostDependency.name(), 'found =', boostDependency.found(), 'version =', boostDependency.version())

#
# When Boost.Charconv is built with GCC, it uses __float128 (via libquadmath) to support to_chars/from_chars on 128-bit
# floats.  Because we link Boost statically, the dependency on libquadmath does not come along for free (Boost's own
# CMake config would add it, but Meson's Boost lookup does not), so we have to ask for it explicitly.  On platforms or
# compilers where libquadmath doesn't exist (eg Clang on Mac), this is a no-op.
#
quadmathDependency = dependency('', required : false)
if boostModules.contains('charconv') and compiler.get_id() == 'gcc'
   quadmathDependency = compiler.find_library('quadmath', required : false, static : true)
   if not quadmathDependency.found()
      quadmathDependency = compiler.find_library('quadmath', required : false)
   endif
   message('libquadmath found =', quadmathDependency.found())
endif

#
# Extra requirements for Boost Stacktrace
#
# Per https://www.boost.org/doc/libs/1_76_0/doc/html/stacktrace/configuration_and_build.html, by default
# Boost.Stacktrace is a header-only library.  However, you get better results by linking (either statically or
# dynamically) with a helper library.  Of the various options, it seems like boost_stacktrace_backtrace gives the most
# functionality over the most platforms.  This has dependencies on:
#   - libdl on POSIX platforms -- but see note below
#   - libbacktrace
# The latter is a widely-used cross-platform open source library available at
# https://github.com/ianlancetaylor/libbacktrace.  On some POSIX plaforms it's already either installed on the system
# (eg see https://man7.org/linux/man-pages/man3/backtrace.3.html) or available as an optional component of the GCC
# compiler.  However, it seems this is something that can change over time.  It's a small and stable library, so we
# just build it from sources -- which is done in the `bt` script when you run `bt setup all`.
#
# Just to make things extra fun, in 2021, the GNU compilers did away with libdl and incorporated its functionality into
# libc, per section 2.3 of release info at https://sourceware.org/glibc/wiki/Release/2.34.  This means, if we're using
# the GNU tool chain and libc is v2.34 or newer, then we should NOT look for libdl, as we won't find it!  To find the
# version of libc, you execute 'ldd --version', which gives multi-line output, of which the first line will be something
# such as:
#    ldd (Ubuntu GLIBC 2.35-0ubuntu3.1) 2.35
# In this case, that means libc is version 2.35
#
# If we _don't_ need libdl, we just create an "unrequired" dependency.  This saves having to repeat a bunch of logic
# later on when we get to the main build.
#
# On newer versions of Meson (>= 0.62.0), the dependency() command has special-case code for dealing with libdl being
# built into the compiler.  This means if we write:
#
#    dlDependency = dependency('dl', required : needLibdl, static : true)
#
# then, on Mac for instance, dlDependency.found() can be true without there being any cmake variable such as
# PACKAGE_LIBRARIES (because the library was found by Meson special case code, not by cmake).
#
# The good news is that, on Mac and Linux, there's a more elegant way of handling the dl dependency, which relies on the
# fact that opening a shared library is a POSIX operation with calls declared in a POSIX-defined header (see eg
# https://man7.org/linux/man-pages/man0/dlfcn.h.0p.html).  We just ask the compiler whether it has dlopen() built-in,
# and, if not, please can it tell us where to find it!
#
# (On Windows, we don't need the dl dependency because Windows doesn't have the POSIX interface for shared library
# opening, and Boost Stacktrace doesn't seem to need anything in its place.)
#
dlDependency = declare_dependency()
if host_machine.system() != 'windows'
   if not compiler.has_function('dlopen', prefix: '#include <dlfcn.h>')
      dlDependency = compiler.find_library('dl', has_headers: 'dlfcn.h')
   endif
endif

# Note that, unlike, say, the parameters to include_directories(), the dirs argument to find_library() must be absolute
# paths
libbacktraceDir = join_paths(meson.project_source_root(), 'third-party/libbacktrace/.libs')
backtraceDependency = compiler.find_library('backtrace',
                                            required : true,
                                            static : true,
                                            dirs : [libbacktraceDir])

#======================================== Find the other libraries we depend on ========================================
#
# See https://mesonbuild.com/Reference-manual_returned_dep.html for what info we can pull from a dependency object
#
# For BeerXML processing we need libxml2.  (Previously we used Xerces-C++ and Xalan-C++.)
#
# Although Meson can find libraries directly, we have been telling it to use CMake's find_package() instead, as this
# gives us access to the paths of the libraries (which we want to export for the packaging scripts -- see various
# comments about shared libraries in the `bt` build tool script).  Note that this means we need the CMake name of the
# library rather than the Meson one.  (Eg 'xerces-c' = Meson name, 'XercesC' = CMake name.)  To find CMake module
# names, look at https://cmake.org/cmake/help/latest/manual/cmake-modules.7.html
#
# libxml2 version 2.9.14 is the maximum available in Ubuntu 24.04 (Noble), which is the oldest version of Ubuntu we
# support.  However, on Mac, as at 2026-12-05, only 2.9.13 is available.
#
libxml2Dependency = dependency('LibXml2',
                               method : 'cmake',
                               version : '>=2.9.13',
                               required : true,
                               static : true)
libxml2LibPaths = libxml2Dependency.get_variable(cmake : 'PACKAGE_LIBRARIES')
message('libxml2 Library:', libxml2Dependency.name(), 'found =', libxml2Dependency.found(),
        'version =', libxml2Dependency.version(), 'path(s)=', libxml2LibPaths)
sharedLibraryPaths += libxml2LibPaths


#======================================================= OpenSSL =======================================================
# This is needed for us to use https with Boost.Asio
#
# 3.0.13 is the most recent version of OpenSSL available on Ubuntu 24.04, which is the oldest version of Ubuntu we
# support, so that's the minimum we specify here.
#
openSslDependency = dependency('OpenSSL',
                               version : '>=3.0.13',
                               required : true ###,static : true
                                 )
#openSslLibPaths = openSslDependency.get_variable(cmake : 'PACKAGE_LIBRARIES')
message('OpenSSL Library:', openSslDependency.name(), 'found =', openSslDependency.found(),
        'version =', openSslDependency.version())
#sharedLibraryPaths += openSslLibPaths

#================================================== Sourcemeta Blaze ===================================================
#
# Although we previously used Valijson for JSON schema validation, it does not support more recent versions of the JSON
# Schema standard.  As of 2026-08, it seems full support for the 2020-12 standard is still a long way off (see eg
# https://bowtie.report/#/implementations/cpp-valijson).
#
# So we have switched to Sourcemeta Blaze (https://github.com/sourcemeta/blaze).  Per the instructions at
# https://blaze.sourcemeta.com/, we add it as a git submodule.  However, as with libbacktrace, the build is done in
# scripts/btDependencies.py.  (You might imagine that we could compile it as a subproject here.  However, this turns out
# to be surprisingly painful because lots of the compiler flags from Blaze and its internal sourcemeta dependencies leak
# up to this project and break things.  In theory, you can limit this "leaking" by using Meson's `partial_dependency`
# command, but, in practice, it's fiddly and fragile.)
#
# We periodically need to run the following, to update to the latest version of Blaze:
#
#    git submodule update --remote third-party/blaze
#    git add third-party/blaze
#    git commit -m "Update Blaze submodule"
#
# In order for Meson to find Blaze as a dependency, we need to "outsource" things to CMake's `find_package()` command
# (via the `method : 'cmake'` option on Meson's `dependency()` command).  This is a bit fiddly because Blaze consists of
# multiple static libraries, so we need it to find its own dependencies.  There are a couple of options we can pass in
# to CMake's `find_package()`:
#
#    CMAKE_PREFIX_PATH is a "Semicolon-separated list of directories specifying installation prefixes to be searched by
#                      the find_package(), find_program(), find_library(), find_file(), and find_path() commands. Each
#                      command will add appropriate subdirectories (like bin, lib, or include) as specified in its own
#                      documentation."
#
#    CMAKE_MODULE_PATH is a "semicolon-separated list of directories, represented using forward slashes, specifying a
#                      search path for CMake modules to be loaded by the include() or find_package() commands before
#                      checking the default modules that come with CMake".  What this means is that it's a place CMake
#                      looks for a FindFoobar.cmake file when you invoke find_package(Foobar).  If you don't have a
#                      FindFoobar.cmake file, you should instead use CMAKE_PREFIX_PATH to provide the path to a
#                      directory containing FoobarConfig.cmake or foobar-config.cmake.
#
# In theory we shouldn't need to worry about either of these if Blaze is installed to a "Standard" location (eg
# subdirectories of /usr/local/lib and /usr/local/include on Ubuntu).  However, things aren't simple on all platforms.
#
# One thing to understand is that, per https://cmake.org/cmake/help/latest/command/find_package.html, `find_package()`
# can run in two different modes:
#
#    Module Mode: CMake searches for a file called Find<PackageName>.cmake, looking first in the locations listed in the
#                 CMAKE_MODULE_PATH, then among the Find Modules provided by the CMake installation.
#
#    Config Mode: CMake searches for a file matching <PackageName>.cps, <lowercasePackageName>.cps,
#                 <lowercasePackageName>-config.cmake, or <PackageName>Config.cmake.
#
# Depending on how CMake is invoked, it runs either Module Mode or Config Mode but then potentially falls back to the
# other mode if the package is not found.
#
# Blaze provides cmake/FindCore.cmake, for Blaze to find its Core dependency in Module Mode, but this is for building
# Blaze, and is not part of its install.  There is no FindBlaze.cmake, because Blaze does not need to know how to find
# itself(!)  Moreover, setting CMAKE_MODULE_PATH to the third-party/blaze/cmake directory is counterproductive: it
# results in the `dependency()` command below failing.
#
# To avoid confusing errors about not being able to find FindBlaze.cmake, we would prefer CMake to fun in Config Mode
# first.  Per https://cmake.org/cmake/help/latest/variable/CMAKE_FIND_PACKAGE_PREFER_CONFIG.html, we can do this via the
# CMAKE_FIND_PACKAGE_PREFER_CONFIG variable.
#
# We need CMake to be able to find core-config.cmake and blaze-config.cmake.  These are in the ./core and ./blaze
# subdirectories of wherever Blaze is installed (eg /usr/local/lib/cmake/core and /usr/local/lib/cmake/blaze if
# installed to default location on Ubuntu.
#
# The trouble is that, on Windows, the default install location puts these files at
# '/c/Program Files (x86)/blaze/lib/cmake/blaze' and '/c/Program Files (x86)/blaze/lib/cmake/core' (from an MSYS2 point
# of view).  And, for some reason, that means CMake doesn't find them when Meson invokes it from inside the MSYS2
# environment.
#
# So, we take a leaf out of Blaze's own nightly builds and "install" Blaze to third-party/blaze/build/dist.  Then we
# use CMAKE_PREFIX_PATH to tell CMake where Blaze is installed.  (It takes a bit of trial-and-error to understand which
# directory CMake needs here.  It turns out it's the top-level one and lib/cmake gets added automatically inside CMake.)
#
# For reasons I have not got to the bottom of, this does not work on every platform.  In some cases (Ubuntu IIRC), I
# only mananged to get things working with Blaze installed in the default location.  So, for now, as a sledgehammer
# solution, we install Blaze to _both_ locations and let Meson/CMake find whichever one it can.  TODO: One day we should
# find a cleaner solution.
#
# There is a specific Meson dependency() option, `cmake_module_path`, for setting CMAKE_MODULE_PATH (which, per above we
# do NOT want to set).  However, for some reason, there is _not_ a `cmake_prefix_path` option.  Fortunately, we can also
# pass settings to CMake via the poorly-documented `cmake_args` option.
#
blazeDistDir = join_paths(meson.project_source_root(), 'third-party/blaze/build/dist')
message('blazeDistDir:', blazeDistDir)
blazeBlazeDir = join_paths(blazeDistDir, 'lib/cmake/blaze')
message('blazeBlazeDir:', blazeBlazeDir)
blazeCoreDir = join_paths(blazeDistDir, 'lib/cmake/core')
message('blazeCoreDir:', blazeCoreDir)
blazeDependencies = dependency('Blaze',
                               method : 'cmake',
                               modules : ['sourcemeta::core::json'      ,
                                          'sourcemeta::blaze::compiler' ,
                                          'sourcemeta::blaze::evaluator',
                                          'sourcemeta::blaze::output'    ],
                               # Blaze components are
                               #   - alterschema
                               #   - bundle
                               #   - canonicalizer
                               #   - codegen
                               #   - compiler
                               #   - configuration
                               #   - editor
                               #   - evaluator
                               #   - format
                               #   - foundation
                               #   - output
                               #   - test
                               components : ['compiler' ,
                                             'evaluator',
                                             'output'   ],
                               # Per https://cmake.org/cmake/help/latest/variable/CMAKE_FIND_DEBUG_MODE.html, setting
                               # CMAKE_FIND_DEBUG_MODE gives "extra find call information ... to standard error"
                               cmake_args : [
                                  '-DCMAKE_PREFIX_PATH=' + blazeDistDir,
                                  '-DCMAKE_FIND_PACKAGE_PREFER_CONFIG=TRUE',
                                  '-DCMAKE_FIND_DEBUG_MODE=TRUE',
                                  '-DBlaze_DIR=' + blazeBlazeDir,
                                  '-DCore_DIR=' + blazeCoreDir,
                               ],
                               required : true)

#==================================================== Other headers ====================================================
# Other directories to search in for headers.  Meson will barf an error if any of these directories does not exist.
includeDirs = include_directories('src',
                                  'third-party/libbacktrace')

#=======================================================================================================================
#============================================== Extra Apple dependencies ===============================================
#=======================================================================================================================
if host_machine.system() == 'darwin'
   # Statically linking Xalan, Xerces etc requires CFStringLowercase, CFStringUppercase, etc on Mac
   corefoundationDependency = dependency(
      'appleframeworks',
      modules: ['CoreFoundation'],
      required: false,
   )
endif

#=======================================================================================================================
#===================================================== Input Files =====================================================
#=======================================================================================================================
# Sub-directories of the one containing this (meson.build) file are
#    src          = C++ source code
#    ui           = QML UI layout files
#    data         = Binary files, including sounds and default database
#    translations = Translated texts
#    mac          = Mac-specific files (desktop icon)
#    win          = Windows-specific files (desktop icon)
#    packaging    = Packaging-related config
#=======================================================================================================================

#
# List of the C++ source files that are common to the app and the unit tests - ie all .cpp files _except_ main.cpp and
# test.cpp
#
# See https://mesonbuild.com/FAQ.html#why-cant-i-specify-target-files-with-a-wildcard for why it is strongly recommended
# not to use wildcard specification.  (This is common to many build systems.)
#
# You can recreate the body of this list by running the following from the bash prompt in the mbuild directory:
#    find ../src -name '*.cpp' | grep -v 'src/unitTests/' | grep -v '/main.cpp$' | sed "s+^../+   \'+; s+$+\',+" | LC_ALL=C sort
#
# (See https://stackoverflow.com/questions/68319427/bash-sort-command-do-not-treat-dots for why LC_ALL=C is needed!)
#
# The files() wrapper around the array ensures that all the files exist and means you don't have to worry as much about
# subdirectories as you might otherwise -- see https://mesonbuild.com/Reference-manual_functions.html#files
#
commonSourceFiles = files([
   'src/AboutDialog.cpp',
   'src/Application.cpp',
   'src/BeerColorWidget.cpp',
   'src/BoilTimer.cpp',
   'src/BrewDayFormatter.cpp',
   'src/BrewDayScrollWidget.cpp',
   'src/BrewLogWidget.cpp',
   'src/BtColor.cpp',
   'src/BtDatePopup.cpp',
   'src/BtHorizontalTabs.cpp',
   'src/BtSplashScreen.cpp',
   'src/BtTabWidget.cpp',
   'src/BtTextEdit.cpp',
   'src/HelpDialog.cpp',
   'src/Html.cpp',
   'src/IbuGuSlider.cpp',
   'src/LatestReleaseFinder.cpp',
   'src/Localization.cpp',
   'src/Logging.cpp',
   'src/MainWindow.cpp',
   'src/MashAutoAdjuster.cpp',
   'src/NewRecipeDialog.cpp',
   'src/OptionDialog.cpp',
   'src/PrintAndPreviewDialog.cpp',
   'src/RadarChart.cpp',
   'src/RangedSlider.cpp',
   'src/RecipeFormatter.cpp',
   'src/ScreenshotTaker.cpp',
   'src/StockFormatter.cpp',
   'src/StockWindow.cpp',
   'src/StyleRangeWidget.cpp',
   'src/TimerListDialog.cpp',
   'src/TimerWidget.cpp',
   'src/WaterAutoAdjuster.cpp',
   'src/BrewReadyBeersWindow.cpp',
   'src/calculations/Algorithms.cpp',
   'src/calculations/ColorMethods.cpp',
   'src/calculations/IbuMethods.cpp',
   'src/calculations/MashFermentability.cpp',
   'src/calculations/OgCorrection.cpp',
   'src/calculations/Priming.cpp',
   'src/calculations/RefractometerMethods.cpp',
   'src/catalogs/BoilCatalog.cpp',
   'src/catalogs/EquipmentCatalog.cpp',
   'src/catalogs/FermentableCatalog.cpp',
   'src/catalogs/FermentationCatalog.cpp',
   'src/catalogs/HopCatalog.cpp',
   'src/catalogs/MashCatalog.cpp',
   'src/catalogs/MiscCatalog.cpp',
   'src/catalogs/StyleCatalog.cpp',
   'src/catalogs/WaterCatalog.cpp',
   'src/catalogs/YeastCatalog.cpp',
   'src/config/PersistentSettings.cpp',
   'src/config/PersistentSettingsMigrator.cpp',
   'src/database/BtSqlQuery.cpp',
   'src/database/Database.cpp',
   'src/database/DatabaseSchemaHelper.cpp',
   'src/database/DbTransaction.cpp',
   'src/database/DefaultContentLoader.cpp',
   'src/database/ObjectStore.cpp',
   'src/database/ObjectStoreTyped.cpp',
   'src/editors/BoilEditor.cpp',
   'src/editors/BoilStepEditor.cpp',
   'src/editors/EquipmentEditor.cpp',
   'src/editors/FermentableEditor.cpp',
   'src/editors/FermentationEditor.cpp',
   'src/editors/FermentationStepEditor.cpp',
   'src/editors/HopEditor.cpp',
   'src/editors/ItemEditor.cpp',
   'src/editors/MashEditor.cpp',
   'src/editors/MashStepEditor.cpp',
   'src/editors/MiscEditor.cpp',
   'src/editors/StockPurchaseFermentableEditor.cpp',
   'src/editors/StockPurchaseHopEditor.cpp',
   'src/editors/StockPurchaseMiscEditor.cpp',
   'src/editors/StockPurchaseYeastEditor.cpp',
   'src/editors/StockUseIngredientEditor.cpp',
   'src/editors/StyleEditor.cpp',
   'src/editors/WaterEditor.cpp',
   'src/editors/YeastEditor.cpp',
   'src/measurement/Amount.cpp',
   'src/measurement/CurrencyAmount.cpp',
   'src/measurement/Measurement.cpp',
   'src/measurement/NonPhysicalQuantity.cpp',
   'src/measurement/PhysicalQuantity.cpp',
   'src/measurement/Qualitative.cpp',
   'src/measurement/QuantityFieldType.cpp',
   'src/measurement/SucroseConversion.cpp',
   'src/measurement/SystemOfMeasurement.cpp',
   'src/measurement/Unit.cpp',
   'src/measurement/UnitSystem.cpp',
   'src/model/Boil.cpp',
   'src/model/BoilStep.cpp',
   'src/model/BrewLog.cpp',
   'src/model/Equipment.cpp',
   'src/model/Fermentable.cpp',
   'src/model/Fermentation.cpp',
   'src/model/FermentationStep.cpp',
   'src/model/Folder.cpp',
   'src/model/Hop.cpp',
   'src/model/Ingredient.cpp',
   'src/model/IngredientRequirement.cpp',
   'src/model/Instruction.cpp',
   'src/model/Mash.cpp',
   'src/model/MashStep.cpp',
   'src/model/Misc.cpp',
   'src/model/NamedEntity.cpp',
   'src/model/NamedParameterBundle.cpp',
   'src/model/OutlineableNamedEntity.cpp',
   'src/model/OwnedByRecipe.cpp',
   'src/model/Recipe.cpp',
   'src/model/RecipeAddition.cpp',
   'src/model/RecipeAdditionFermentable.cpp',
   'src/model/RecipeAdditionHop.cpp',
   'src/model/RecipeAdditionMisc.cpp',
   'src/model/RecipeAdditionYeast.cpp',
   'src/model/RecipeStockStatus.cpp',
   'src/model/RecipeUtils.cpp',
   'src/model/Step.cpp',
   'src/model/StepExtended.cpp',
   'src/model/StockPurchase.cpp',
   'src/model/StockPurchaseFermentable.cpp',
   'src/model/StockPurchaseHop.cpp',
   'src/model/StockPurchaseMisc.cpp',
   'src/model/StockPurchaseYeast.cpp',
   'src/model/StockOverview.cpp',
   'src/model/StockUse.cpp',
   'src/model/StockUseIngredient.cpp',
   'src/model/Style.cpp',
   'src/model/Water.cpp',
   'src/model/Yeast.cpp',
   'src/qtModels/listModels/BoilListModel.cpp',
   'src/qtModels/listModels/EquipmentListModel.cpp',
   'src/qtModels/listModels/FermentableListModel.cpp',
   'src/qtModels/listModels/FermentationListModel.cpp',
   'src/qtModels/listModels/HopListModel.cpp',
   'src/qtModels/listModels/MashListModel.cpp',
   'src/qtModels/listModels/MashStepListModel.cpp',
   'src/qtModels/listModels/MiscListModel.cpp',
   'src/qtModels/listModels/RecipeAdditionFermentableListModel.cpp',
   'src/qtModels/listModels/RecipeAdditionHopListModel.cpp',
   'src/qtModels/listModels/RecipeAdditionMiscListModel.cpp',
   'src/qtModels/listModels/RecipeAdditionYeastListModel.cpp',
   'src/qtModels/listModels/RecipeListModel.cpp',
   'src/qtModels/listModels/StyleListModel.cpp',
   'src/qtModels/listModels/WaterListModel.cpp',
   'src/qtModels/listModels/YeastListModel.cpp',
   'src/qtModels/sortFilterProxyModels/NamedEntitySortFilterProxyModel.cpp',
   'src/qtModels/tableModels/BoilStepTableModel.cpp',
   'src/qtModels/tableModels/BoilTableModel.cpp',
   'src/qtModels/tableModels/BtTableModel.cpp',
   'src/qtModels/tableModels/EquipmentTableModel.cpp',
   'src/qtModels/tableModels/FermentableTableModel.cpp',
   'src/qtModels/tableModels/FermentationStepTableModel.cpp',
   'src/qtModels/tableModels/FermentationTableModel.cpp',
   'src/qtModels/tableModels/HopTableModel.cpp',
   'src/qtModels/tableModels/MashStepTableModel.cpp',
   'src/qtModels/tableModels/MashTableModel.cpp',
   'src/qtModels/tableModels/MergeTableModel.cpp',
   'src/qtModels/tableModels/MiscTableModel.cpp',
   'src/qtModels/tableModels/RecipeAdditionFermentableTableModel.cpp',
   'src/qtModels/tableModels/RecipeAdditionHopTableModel.cpp',
   'src/qtModels/tableModels/RecipeAdditionMiscTableModel.cpp',
   'src/qtModels/tableModels/RecipeAdditionYeastTableModel.cpp',
   'src/qtModels/tableModels/RecipeTableModel.cpp',
   'src/qtModels/tableModels/StockCheckTableModel.cpp',
   'src/qtModels/tableModels/StockUseFermentableTableModel.cpp',
   'src/qtModels/tableModels/StockUseHopTableModel.cpp',
   'src/qtModels/tableModels/StockUseMiscTableModel.cpp',
   'src/qtModels/tableModels/StockUseYeastTableModel.cpp',
   'src/qtModels/tableModels/StyleTableModel.cpp',
   'src/qtModels/tableModels/WaterTableModel.cpp',
   'src/qtModels/tableModels/BrewReadyBeersTableModel.cpp',
   'src/qtModels/tableModels/YeastTableModel.cpp',
   'src/serialization/ImportExport.cpp',
   'src/serialization/json/JsonCoding.cpp',
   'src/serialization/json/JsonMeasureableUnitsMapping.cpp',
   'src/serialization/json/JsonRecord.cpp',
   'src/serialization/json/JsonRecordDefinition.cpp',
   'src/serialization/json/JsonSchema.cpp',
   'src/serialization/json/JsonUtils.cpp',
   'src/serialization/json/JsonXPath.cpp',
   'src/serialization/json/beerJson/BeerJson.cpp',
   'src/serialization/json/dotBeer/DotBeer.cpp',
   'src/serialization/xml/BeerXml.cpp',
   'src/serialization/xml/BeerXmlPreprocessor.cpp',
   'src/serialization/xml/BeerXmlRepairer.cpp',
   'src/serialization/xml/XmlCoding.cpp',
   'src/serialization/xml/XmlDocument.cpp',
   'src/serialization/xml/XmlErrorHandler.cpp',
   'src/serialization/xml/XmlLibHelpers.cpp',
   'src/serialization/xml/XmlMashRecord.cpp',
   'src/serialization/xml/XmlRecipeRecord.cpp',
   'src/serialization/xml/XmlRecord.cpp',
   'src/serialization/xml/XmlRecordDefinition.cpp',
   'src/serialization/xml/XmlSchema.cpp',
   'src/serialization/xml/XmlSchemaOutline.cpp',
   'src/tools/AlcoholTool.cpp',
   'src/tools/AncestorDialog.cpp',
   'src/tools/HydrometerTool.cpp',
   'src/tools/MergeDialog.cpp',
   'src/tools/OgCorrectionTool.cpp',
   'src/tools/PitchDialog.cpp',
   'src/tools/PrimingDialog.cpp',
   'src/tools/RefractoDialog.cpp',
   'src/tools/ScaleRecipeTool.cpp',
   'src/tools/StrikeWaterDialog.cpp',
   'src/tools/TimerMainDialog.cpp',
   'src/tools/UnitConversionTool.cpp',
   'src/trees/NamedEntityTreeModel.cpp',
   'src/trees/NamedEntityTreeSortFilterProxyModel.cpp',
   'src/trees/NamedEntityTreeView.cpp',
   'src/trees/RecipeTreeModel.cpp',
   'src/trees/RecipeTreeView.cpp',
   'src/trees/TreeModel.cpp',
   'src/trees/TreeModelChangeGuard.cpp',
   'src/trees/TreeNode.cpp',
   'src/trees/TreeView.cpp',
   'src/undoRedo/SimpleUndoableUpdate.cpp',
   'src/undoRedo/Undoable.cpp',
   'src/undoRedo/UndoableAutoAdjust.cpp',
   'src/uiUtils/IndicateAlwaysOnHand.cpp',
   'src/utils/BtException.cpp',
   'src/utils/BtStringConst.cpp',
   'src/utils/BtStringStream.cpp',
   'src/utils/ColumnInfo.cpp',
   'src/utils/EnumStringMapping.cpp',
   'src/utils/FileSystemHelpers.cpp',
   'src/utils/Fonts.cpp',
   'src/utils/FuzzyCompare.cpp',
   'src/utils/ImportRecordCount.cpp',
   'src/utils/MetaTypes.cpp',
   'src/utils/NamedEntityMerge.cpp',
   'src/utils/OStreamWriterForQFile.cpp',
   'src/utils/OptionalHelpers.cpp',
   'src/utils/PropertyHelper.cpp',
   'src/utils/PropertyPath.cpp',
   'src/utils/TimerUtils.cpp',
   'src/utils/TypeInfo.cpp',
   'src/utils/TypeLookup.cpp',
   'src/utils/WindowDistributor.cpp',
   'src/widgets/Animator.cpp',
   'src/widgets/BtComboBoxBool.cpp',
   'src/widgets/BtComboBoxEnum.cpp',
   'src/widgets/BtComboBoxNamedEntity.cpp',
   'src/widgets/BtComboBoxObject.cpp',
   'src/widgets/BtLineEditCurrency.cpp',
   'src/widgets/BtOptionalDateEdit.cpp',
   'src/widgets/CommonContextMenus.cpp',
   'src/widgets/EnumeratedItemsWidget.cpp',
   'src/widgets/InfoButton.cpp',
   'src/widgets/InfoText.cpp',
   'src/widgets/LockAndShareBar.cpp',
   'src/widgets/RecipeExtrasWidget.cpp',
   'src/widgets/RecipeNotesWidget.cpp',
   'src/widgets/RecipeWaterWidget.cpp',
   'src/widgets/SelectionControl.cpp',
   'src/widgets/StockCheckWidget.cpp',
   'src/widgets/SmartAmountSettings.cpp',
   'src/widgets/SmartAmounts.cpp',
   'src/widgets/SmartDigitWidget.cpp',
   'src/widgets/SmartField.cpp',
   'src/widgets/SmartLabel.cpp',
   'src/widgets/SmartLineEdit.cpp',
   'src/widgets/SmartValueDisplay.cpp',
   'src/widgets/StockManager.cpp',
   'src/widgets/StockManagerIngredient.cpp',
   'src/widgets/TableViewKeys.cpp',
   'src/widgets/ToggleSwitch.cpp',
   'src/widgets/TrailingIconDelegate.cpp',
   'src/widgets/UnitAndScalePopUpMenu.cpp',
])

applicationMainSourceFile = files([
   'src/main.cpp'
])

#
# Extra files we compile for unit testing
#
unitTestExtraSourceFiles = files([
   'src/unitTests/BeerXmlTests.cpp',
   'src/unitTests/CoreTests.cpp',
   'src/unitTests/DatabaseTests.cpp',
   'src/unitTests/LargeFileImportTests.cpp',
   'src/unitTests/LocalizationTests.cpp',
   'src/unitTests/MainWindowTests.cpp',
   'src/unitTests/MashAutoAdjusterTests.cpp',
   'src/unitTests/MashFermentabilityTests.cpp',
   'src/unitTests/MeasurementTests.cpp',
   'src/unitTests/MergeTests.cpp',
   'src/unitTests/ModelPropertyTests.cpp',
   'src/unitTests/OptionDialogTests.cpp',
   'src/unitTests/PersistentSettingsTests.cpp',
   'src/unitTests/RecipeCalcTests.cpp',
   'src/unitTests/RecipeExtrasWidgetTests.cpp',
   'src/unitTests/SerializationTests.cpp',
   'src/unitTests/TestClassBase.cpp',
   'src/unitTests/TestData.cpp',
   'src/unitTests/TestEnvironment.cpp',
   'src/unitTests/TestMain.cpp',
   'src/unitTests/ToolTests.cpp',
   'src/unitTests/WaterAutoAdjusterTests.cpp',
])

#
# These are the headers that need to be processed by the Qt Meta Object Compiler (MOC).  Note that this is _not_ all the
# headers in the project.  Also, note that there is a separate (trivial) list of MOC headers for the unit test runner.
#
# You can recreate the body of this list by running the following from the bash prompt in the mbuild directory:
#    grep -rl '^ *Q_OBJECT' ../src | grep -v src/unitTests/ | LC_ALL=C sort | sed "s+^../src/+   \'src/+; s/$/\',/"
#
# (See https://stackoverflow.com/questions/68319427/bash-sort-command-do-not-treat-dots for why LC_ALL=C is needed!)
#
mocHeaders = files([
   'src/AboutDialog.h',
   'src/BeerColorWidget.h',
   'src/BrewDayFormatter.h',
   'src/BrewDayScrollWidget.h',
   'src/BrewLogWidget.h',
   'src/BtDatePopup.h',
   'src/BtSplashScreen.h',
   'src/BtTabWidget.h',
   'src/BtTextEdit.h',
   'src/HelpDialog.h',
   'src/IbuGuSlider.h',
   'src/LatestReleaseFinder.h',
   'src/MainWindow.h',
   'src/NewRecipeDialog.h',
   'src/OptionDialog.h',
   'src/PrintAndPreviewDialog.h',
   'src/RangedSlider.h',
   'src/RecipeFormatter.h',
   'src/StockWindow.h',
   'src/StyleRangeWidget.h',
   'src/TimerListDialog.h',
   'src/TimerWidget.h',
   'src/BrewReadyBeersWindow.h',
   'src/BoilTimer.h',
   'src/catalogs/BoilCatalog.h',
   'src/catalogs/EquipmentCatalog.h',
   'src/catalogs/FermentableCatalog.h',
   'src/catalogs/FermentationCatalog.h',
   'src/catalogs/HopCatalog.h',
   'src/catalogs/MashCatalog.h',
   'src/catalogs/MiscCatalog.h',
   'src/catalogs/StyleCatalog.h',
   'src/catalogs/WaterCatalog.h',
   'src/catalogs/YeastCatalog.h',
   'src/database/ObjectStore.h',
   'src/editors/BoilEditor.h',
   'src/editors/BoilStepEditor.h',
   'src/editors/EquipmentEditor.h',
   'src/editors/FermentableEditor.h',
   'src/editors/FermentationEditor.h',
   'src/editors/FermentationStepEditor.h',
   'src/editors/HopEditor.h',
   'src/editors/MashEditor.h',
   'src/editors/MashStepEditor.h',
   'src/editors/MiscEditor.h',
   'src/editors/StockPurchaseFermentableEditor.h',
   'src/editors/StockPurchaseHopEditor.h',
   'src/editors/StockPurchaseMiscEditor.h',
   'src/editors/StockPurchaseYeastEditor.h',
   'src/editors/StockUseIngredientEditor.h',
   'src/editors/StyleEditor.h',
   'src/editors/WaterEditor.h',
   'src/editors/YeastEditor.h',
   'src/model/Boil.h',
   'src/model/BoilStep.h',
   'src/model/BrewLog.h',
   'src/model/Equipment.h',
   'src/model/Fermentable.h',
   'src/model/Fermentation.h',
   'src/model/FermentationStep.h',
   'src/model/Folder.h',
   'src/model/Hop.h',
   'src/model/Ingredient.h',
   'src/model/Instruction.h',
   'src/model/Mash.h',
   'src/model/MashStep.h',
   'src/model/Misc.h',
   'src/model/NamedEntity.h',
   'src/model/OutlineableNamedEntity.h',
   'src/model/OwnedByRecipe.h',
   'src/model/Recipe.h',
   'src/model/RecipeAddition.h',
   'src/model/RecipeAdditionFermentable.h',
   'src/model/RecipeAdditionHop.h',
   'src/model/RecipeAdditionMisc.h',
   'src/model/RecipeAdditionYeast.h',
   'src/model/Step.h',
   'src/model/StepExtended.h',
   'src/model/StockPurchase.h',
   'src/model/StockPurchaseFermentable.h',
   'src/model/StockPurchaseHop.h',
   'src/model/StockPurchaseMisc.h',
   'src/model/StockPurchaseYeast.h',
   'src/model/StockUse.h',
   'src/model/StockUseIngredient.h',
   'src/model/Style.h',
   'src/model/Water.h',
   'src/model/Yeast.h',
   'src/qtModels/listModels/BoilListModel.h',
   'src/qtModels/listModels/EquipmentListModel.h',
   'src/qtModels/listModels/FermentableListModel.h',
   'src/qtModels/listModels/FermentationListModel.h',
   'src/qtModels/listModels/HopListModel.h',
   'src/qtModels/listModels/MashListModel.h',
   'src/qtModels/listModels/MashStepListModel.h',
   'src/qtModels/listModels/MiscListModel.h',
   'src/qtModels/listModels/RecipeAdditionFermentableListModel.h',
   'src/qtModels/listModels/RecipeAdditionHopListModel.h',
   'src/qtModels/listModels/RecipeAdditionMiscListModel.h',
   'src/qtModels/listModels/RecipeAdditionYeastListModel.h',
   'src/qtModels/listModels/RecipeListModel.h',
   'src/qtModels/listModels/StyleListModel.h',
   'src/qtModels/listModels/WaterListModel.h',
   'src/qtModels/listModels/YeastListModel.h',
   'src/qtModels/sortFilterProxyModels/BoilSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/EquipmentSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/FermentableSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/FermentationSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/HopSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/MashSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/MiscSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/RecipeAdditionFermentableSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/RecipeAdditionHopSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/RecipeAdditionMiscSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/RecipeAdditionYeastSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/RecipeSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/StyleSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/WaterSortFilterProxyModel.h',
   'src/qtModels/sortFilterProxyModels/YeastSortFilterProxyModel.h',
   'src/qtModels/tableModels/BoilStepTableModel.h',
   'src/qtModels/tableModels/BoilTableModel.h',
   'src/qtModels/tableModels/BtTableModel.h',
   'src/qtModels/tableModels/EquipmentTableModel.h',
   'src/qtModels/tableModels/FermentableTableModel.h',
   'src/qtModels/tableModels/FermentationStepTableModel.h',
   'src/qtModels/tableModels/FermentationTableModel.h',
   'src/qtModels/tableModels/HopTableModel.h',
   'src/qtModels/tableModels/MashStepTableModel.h',
   'src/qtModels/tableModels/MashTableModel.h',
   'src/qtModels/tableModels/MergeTableModel.h',
   'src/qtModels/tableModels/MiscTableModel.h',
   'src/qtModels/tableModels/RecipeAdditionFermentableTableModel.h',
   'src/qtModels/tableModels/RecipeAdditionHopTableModel.h',
   'src/qtModels/tableModels/RecipeAdditionMiscTableModel.h',
   'src/qtModels/tableModels/RecipeAdditionYeastTableModel.h',
   'src/qtModels/tableModels/RecipeTableModel.h',
   'src/qtModels/tableModels/StockCheckTableModel.h',
   'src/qtModels/tableModels/StockUseFermentableTableModel.h',
   'src/qtModels/tableModels/StockUseHopTableModel.h',
   'src/qtModels/tableModels/StockUseMiscTableModel.h',
   'src/qtModels/tableModels/StockUseYeastTableModel.h',
   'src/qtModels/tableModels/StyleTableModel.h',
   'src/qtModels/tableModels/WaterTableModel.h',
   'src/qtModels/tableModels/BrewReadyBeersTableModel.h',
   'src/qtModels/tableModels/YeastTableModel.h',
   'src/tools/AlcoholTool.h',
   'src/tools/AncestorDialog.h',
   'src/tools/UnitConversionTool.h',
   'src/tools/HydrometerTool.h',
   'src/tools/MergeDialog.h',
   'src/tools/OgCorrectionTool.h',
   'src/tools/PitchDialog.h',
   'src/tools/PrimingDialog.h',
   'src/tools/RefractoDialog.h',
   'src/tools/ScaleRecipeTool.h',
   'src/tools/StrikeWaterDialog.h',
   'src/tools/TimerMainDialog.h',
   'src/trees/NamedEntityTreeModel.h',
   'src/trees/NamedEntityTreeSortFilterProxyModel.h',
   'src/trees/NamedEntityTreeView.h',
   'src/trees/RecipeTreeModel.h',
   'src/trees/RecipeTreeView.h',
   'src/trees/TreeModel.h',
   'src/trees/TreeView.h',
   'src/widgets/Animator.h',
   'src/widgets/BtComboBoxBool.h',
   'src/widgets/BtComboBoxEnum.h',
   'src/widgets/BtComboBoxNamedEntity.h',
   'src/widgets/BtComboBoxObject.h',
   'src/widgets/BtLineEditCurrency.h',
   'src/widgets/BtOptionalDateEdit.h',
   'src/widgets/EnumeratedItemsWidget.h',
   'src/widgets/InfoButton.h',
   'src/widgets/LockAndShareBar.h',
   'src/widgets/InfoText.h',
   'src/widgets/RecipeExtrasWidget.h',
   'src/widgets/RecipeNotesWidget.h',
   'src/widgets/RecipeWaterWidget.h',
   'src/widgets/SelectionControl.h',
   'src/widgets/StockCheckWidget.h',
   'src/widgets/SmartDigitWidget.h',
   'src/widgets/SmartLabel.h',
   'src/widgets/SmartLineEdit.h',
   'src/widgets/SmartValueDisplay.h',
   'src/widgets/StockManagerIngredient.h',
   'src/widgets/ToggleSwitch.h',
])

unitTestMocHeaders = files([
   'src/unitTests/BeerXmlTests.h',
   'src/unitTests/CoreTests.h',
   'src/unitTests/DatabaseTests.h',
   'src/unitTests/LargeFileImportTests.h',
   'src/unitTests/LocalizationTests.h',
   'src/unitTests/MainWindowTests.h',
   'src/unitTests/MashAutoAdjusterTests.h',
   'src/unitTests/MashFermentabilityTests.h',
   'src/unitTests/MeasurementTests.h',
   'src/unitTests/MergeTests.h',
   'src/unitTests/ModelPropertyTests.h',
   'src/unitTests/OptionDialogTests.h',
   'src/unitTests/PersistentSettingsTests.h',
   'src/unitTests/RecipeCalcTests.h',
   'src/unitTests/RecipeExtrasWidgetTests.h',
   'src/unitTests/SerializationTests.h',
   'src/unitTests/TestClassBase.h',
   'src/unitTests/ToolTests.h',
   'src/unitTests/WaterAutoAdjusterTests.h',
])

#
# List of UI files
#
# You can recreate the body of this list by running the following from the bash prompt in the mbuild directory:
#    find ../ui -name '*.ui' | sort | sed "s+^../ui/+   \'ui/+; s/$/\',/"
#
uiFiles = files([
   'ui/ancestorDialog.ui',
   'ui/boilEditor.ui',
   'ui/boilStepEditor.ui',
   'ui/brewDayScrollWidget.ui',
   'ui/brewLogWidget.ui',
   'ui/BtPrintAndPreview.ui',
   'ui/equipmentEditor.ui',
   'ui/fermentableEditor.ui',
   'ui/fermentationEditor.ui',
   'ui/fermentationStepEditor.ui',
   'ui/hopEditor.ui',
   'ui/mainWindow.ui',
   'ui/mashEditor.ui',
   'ui/mashStepEditor.ui',
   'ui/miscEditor.ui',
   'ui/ogCorrectionTool.ui',
   'ui/optionsDialog.ui',
   'ui/pitchDialog.ui',
   'ui/primingDialog.ui',
   'ui/recipeExtrasWidget.ui',
   'ui/recipeNotesWidget.ui',
   'ui/recipeWaterWidget.ui',
   'ui/refractoDialog.ui',
   'ui/stockCheckWidget.ui',
   'ui/stockPurchaseIngredientEditor.ui',
   'ui/stockUseIngredientEditor.ui',
   'ui/strikeWaterDialog.ui',
   'ui/styleEditor.ui',
   'ui/timerDialog.ui',
   'ui/timerListDialog.ui',
   'ui/timerMainDialog.ui',
   'ui/timerWidget.ui',
   'ui/waterEditor.ui',
   'ui/brewReadyBeersWindow.ui',
   'ui/yeastEditor.ui',
])

#
# List of translation files to update (from translatable strings in the source code) and from which the binary .qm files
# will be generated and shipped.  Note that src/OptionDialog.cpp controls which languages are shown to the user as
# options for the UI
#
# .:TBD:. At the moment we are hitting a warning message similar to the one described at
# https://github.com/mesonbuild/meson/issues/5019.  I _think_ this is a minor Meson bug, but it might be that I've
# misunderstood how best to reference files in subdirectories.
#
translationSourceFiles = files([
   'translations/bt_ca.ts', # Catalan
   'translations/bt_cs.ts', # Czech
   'translations/bt_de.ts', # German
   'translations/bt_en.ts', # English
   'translations/bt_el.ts', # Greek
   'translations/bt_es.ts', # Spanish
   'translations/bt_et.ts', # Estonian
   'translations/bt_eu.ts', # Basque
   'translations/bt_fr.ts', # French
   'translations/bt_gl.ts', # Galician
   'translations/bt_nb.ts', # Norwegian Bokmal
   'translations/bt_it.ts', # Italian
   'translations/bt_lv.ts', # Latvian
   'translations/bt_nl.ts', # Dutch
   'translations/bt_pl.ts', # Polish
   'translations/bt_pt_BR.ts', # Portuguese (Brazil)
   'translations/bt_pt_PT.ts', # Portuguese (Portugal)
   'translations/bt_hu.ts', # Hungarian
   'translations/bt_ru.ts', # Russian
   'translations/bt_sr.ts', # Serbian
   'translations/bt_sv.ts', # Swedish
   'translations/bt_da.ts', # Danish
   'translations/bt_tr.ts', # Turkish
   'translations/bt_zh.ts', # Chinese
])

# List of documentation files to be installed.  Note that ${repoDir}/COPYRIGHT is NOT included here as it needs special
# case handling below.

filesToInstall_docs = files([
  'README.md'
])

filesToInstall_data = files([
   'data/DefaultContent001-OriginalDefaultData.beer',
   'data/DefaultContent002-BJCP_2021_Styles.beer',
   'data/DefaultContent003-Ingredients-Hops-Yeasts.beer',
   'data/DefaultContent004-MoreYeasts.beer',
   'data/DefaultContent005-Fermentables-Recipes.beer',
   'data/DefaultContent006-MashAndWaterProfiles.beer',
])

filesToInstall_icons = files([
   'images/' + projectName + '.svg'
])

filesToInstall_sounds = files([
   'data/sounds/45minLeft.wav',
   'data/sounds/addFuckinHops.wav',
   'data/sounds/aromaHops.wav',
   'data/sounds/beep.wav',
   'data/sounds/bitteringHops.wav',
   'data/sounds/checkBoil.wav',
   'data/sounds/checkFirstRunnings.wav',
   'data/sounds/checkGravity.wav',
   'data/sounds/checkHydrometer.wav',
   'data/sounds/checkMashTemps.wav',
   'data/sounds/checkTemp.wav',
   'data/sounds/clarifyingAgent.wav',
   'data/sounds/cleanup.wav',
   'data/sounds/closeFuckinValves.wav',
   'data/sounds/closeValves.wav',
   'data/sounds/doughIn.wav',
   'data/sounds/drinkAnotherHomebrew.wav',
   'data/sounds/drinkHomebrew.wav',
   'data/sounds/emptyMashTun.wav',
   'data/sounds/extraPropane.wav',
   'data/sounds/flameout.wav',
   'data/sounds/flavorHops.wav',
   'data/sounds/heatWater.wav',
   'data/sounds/mashHops.wav',
   'data/sounds/pitchYeast.wav',
   'data/sounds/sanitize.wav',
   'data/sounds/sparge.wav',
   'data/sounds/startBurner.wav',
   'data/sounds/startChill.wav',
   'data/sounds/stirMash.wav',
])

if host_machine.system() == 'windows'
   filesToInstall_windowsIcon = files([
      'win/icon.rc'
   ])
elif host_machine.system() == 'darwin'
   filesToInstall_macIcons = files([
      'mac/' + capitalisedProjectName + 'Icon.icns'
   ])
endif

# This has to be a string because we're going to pass it into a script.
# AFAICT Meson does not provide a way for you to extract, say, full path from a file object
filesToInstall_changeLogUncompressed = 'CHANGES.markdown'

# Summary copyright file, with names of all authors
filesToInstall_copyright = files([
   'COPYRIGHT'
])

#
# GPL v3 Licence
#
# See https://www.gnu.org/licenses/translations.html for why this is only in English
#
# TBD: We have two files "COPYING.GPLv3" and "LICENSE" with identical content.  I wonder if we can do away with one of
# them
# We cannot wrap this in a files() call because we need to be able to pass the name into join_paths below
#
filesToInstall_license = 'LICENSE'

#=======================================================================================================================
#============================================ Installation sub-directories =============================================
#=======================================================================================================================
# .:TBD:. We don't currently use installSubDir_bin, instead letting Meson decide where to put the binary
if host_machine.system() == 'linux'
   #============================================= Linux Install Directories ============================================
   installSubDir_data = 'share/' + projectName
   installSubDir_doc  = 'share/doc/' + projectName
   installSubDir_bin  = 'bin'
   # According to https://specifications.freedesktop.org/menu-spec/menu-spec-1.0.html#paths, .desktop files need to live
   # in one of the $XDG_DATA_DIRS/applications/.  (Note that $XDG_DATA_DIRS is a colon-separated list of directories,
   # typically defaulting to /usr/local/share/:/usr/share/. but on another system it might be
   # /usr/share/plasma:/usr/local/share:/usr/share:/var/lib/snapd/desktop:/var/lib/snapd/desktop).  When combined with
   # CMAKE_INSTALL_PREFIX, "share/applications" should end up being one of these.
   installSubDir_applications = 'share/applications'
   # It's a similar but slightly more complicated story for where to put icons.  (See
   # https://specifications.freedesktop.org/icon-theme-spec/icon-theme-spec-latest.html#directory_layout for all the
   # details.)
   installSubDir_icons        = 'share/icons'
   # The MetaInfo file needs to get installed to /usr/share/metainfo/%{id}.metainfo.xml.
   installSubDir_metaInfo     = 'share/metainfo'
elif host_machine.system() == 'windows'
   #============================================ Windows Install Directories ===========================================
   installSubDir_data = 'data'
   installSubDir_doc  = 'doc'
   installSubDir_bin  = 'bin'
elif host_machine.system() == 'darwin'
   #============================================== Mac Install Directories =============================================
   installSubDir_data = 'Contents/Resources'
   installSubDir_doc  = 'Contents/Resources/en.lproj'
   installSubDir_bin  = 'Contents/MacOS'
else
   error('Unrecognised target OS type:', host_machine.system())
endif

#============================================== Common Install Directories =============================================
installSubDir_translations = installSubDir_data + '/translations_qm'


#=======================================================================================================================
#=========================================== Qt Meta Object Compilation etc ============================================
#=======================================================================================================================

# Compile Qt's resources collection files (.qrc) into C++ files for compilation
generatedFromQrc = qt.compile_resources(sources : 'resources.qrc')

# Compile Qt's ui files (.ui) into header files.
generatedFromUi = qt.compile_ui(sources : uiFiles)

# Compile Qt's moc files (.moc) into header and/or source files
generatedFromMoc = qt.compile_moc(headers : mocHeaders,
                                  dependencies : qtCommonDependencies)
generatedFromMocForUnitTests = qt.compile_moc(headers : unitTestMocHeaders,
                                              dependencies : qtCommonDependencies)

#
# We need to do two processes with Translation Source (.ts) XML files:
#   - Update them from the source code, ie to ensure they have all the tr(), QObject::tr() etc calls from the .cpp files
#     and all the translatable strings from the .ui files -- which can be done manually from the command line with
#     lupdate
#   - Generate the binary .qm files that ship with the application and are used at run time -- which can be done
#     manually from the command line with lrelease
# Calling qt.compile_translations will do only the latter, so we need to do the former directly
#
#
# NB: From time to time, the name of the `lupdate` command line tool changes.  Normally it is just invoked as `lupdate`
# on all three of our build platforms.  But when we first moved to Qt 6, we had to call `lupdate-qt6` on Windows (but
# still `lupdate` on other platforms).  Then in January 2026, the Windows command changed back to `lupdate` (see file
# list at https://packages.msys2.org/packages/mingw-w64-x86_64-qt6-tools).  Presumably the original change was to allow
# Qt 5 and Qt 6 to coexist.  Anyway, look out for similar shenanigans if and when Qt 7 arrives.
#
lupdate_name = 'lupdate'
if host_machine.system() == 'windows'
#   lupdate_name = 'lupdate-qt6'
   lupdate_name = 'lupdate'
endif
lupdate_executable = find_program(lupdate_name, required : true)

#
# Call lupdate to ensure the .ts files are synced with the source code.  We need:
#    lupdate meson.project_source_root()/src meson.project_source_root()/ui -ts [list of .ts files]
# This tells lupdate to recursively scan the src/ and ui/ subdirectories and update the specified ts files
# Fortunately, we can pass a list of File objects as a parameter to run_command and Meson does the right thing
#
# We make a point here of displaying the output of run_command because we want to show message emitted by lupdate about
# what it did.
#
message(
   'Running lupdate (', lupdate_executable.full_path(), ') on the following ts files:',
   run_command('ls', translationSourceFiles, check: true).stdout()
)
message(
   run_command(lupdate_executable,
               meson.project_source_root() + '/src',
               meson.project_source_root() + '/ui',
               '-ts',
               translationSourceFiles,
               check: true).stdout()
)

# Now we can generate the necessary targets to build translation files with lrelease
# Setting install to true means we want to ship all the .qm files (so users can change language at run time).
translations = qt.compile_translations(ts_files         : translationSourceFiles,
                                       build_by_default : true,
                                       install          : true,
                                       install_dir      : installSubDir_translations)

#=======================================================================================================================
#=============================================== Lists of Dependencies =================================================
#=======================================================================================================================
commonDependencies = [
   qtCommonDependencies,
   libxml2Dependency,
   boostDependency,
   quadmathDependency,
   dlDependency,
   openSslDependency, # This isn't strictly needed for the testRunner, but no harm comes from including it
   backtraceDependency,
   blazeDependencies
]
mainExeDependencies = commonDependencies + qtMainExeDependencies
testRunnerDependencies = commonDependencies + qtTestRunnerDependencies

#=======================================================================================================================
#================================================= Exported variables ==================================================
#=======================================================================================================================
#
# There are a number of places where we want to "export" variables from this file.  In a couple of instances we are
# generating a file (using configure_file()) and in other places we are running a shell script (with run_command() or
# run_target()).  Although it's not always the exact same set of variables that we need to export, there is, I think,
# enough overlap that it's worth defining all the exports once to avoid repeating ourselves.
#
# The file generation and script execution take different types of object for their "exported variables": a
# Configuration Data (cfg_data) object (see https://mesonbuild.com/Reference-manual_returned_cfg_data.html) in for the
# former and an Environment (env) object (see https://mesonbuild.com/Reference-manual_returned_env.html) for the latter.
# Fortunately however, both types of object can be constructed from a Dictionary (see
# https://mesonbuild.com/Syntax.html#dictionaries), so that is what we define here.
#
# Also, note that the export is done during build, not install, so, eg the value of prefix below will typically _not_ be
# affected by any `--destdir` option passed in to `meson install` because the generation was done previously when
# `meson compile` was called.
#
exportedVariables = {
   'CONFIG_VERSION_STRING'       : meson.project_version(),
   'CONFIG_DATA_DIR'             : prefix + '/' + installSubDir_data, # This is a bit of a hack...
   'CONFIG_APPLICATION_NAME_UC'  : capitalisedProjectName,
   'CONFIG_APPLICATION_NAME_LC'  : projectName,
   'CONFIG_APPLICATION_NAME_AC'  : projectName.to_upper(),
   'CONFIG_EXECUTABLE_NAME'      : mainExecutableFileName,
   # NB CMAKE_HOST_SYSTEM means something different than meson host_machine
   'CONFIG_BUILD_SYSTEM'         : build_machine.system(),
   'CONFIG_RUN_SYSTEM'           : host_machine.system(),
   'CONFIG_CXX_COMPILER_ID'      : compiler.get_id(),
   # Meson doesn't directly give you a way to obtain the current date and time.  But it does allow you turn an external
   # command, so this is one way to get it - relying on the fact that MSYS2 on Windows, Linux and Mac all have date
   # available from the command line.
   'CONFIG_BUILD_TIMESTAMP'      : run_command('date', check: true).stdout().strip(),
   # Similarly, an approximate date (eg February 2023) is generated for use on man pages
   'CONFIG_BUILD_MONTH_AND_YEAR' : run_command('date', '+"%B %Y"', check: true).stdout().strip(),
   #
   # This is exported for generating the compressed changelog for building a Debian package
   #
   'CONFIG_CHANGE_LOG_UNCOMPRESSED' : join_paths(meson.current_source_dir(), filesToInstall_changeLogUncompressed),

   # See https://www.debian.org/doc/debian-policy/ch-binary.html#s-maintainer for more on the "maintainer", but
   # essentially it's a required package property that needs to be either one person or a group mailing list.  In the
   # latter case, the individual maintainers need be listed in a separate property called "uploaders".  Right now, we
   # don't have a mailing list, so this is a moot point.
   #
   # Also note, per https://www.debian.org/doc/debian-policy/ch-controlfields.html#s-f-maintainer, that it's simplest
   # to avoid having full stops in the maintainer's name.
   'CONFIG_PACKAGE_MAINTAINER'      : 'Matt Young <mfsy@yahoo.com>',
   # The Snap Store needs a simpler version of the maintainer email
   'CONFIG_PACKAGE_MAINTAINER_RAW'  : 'mfsy@yahoo.com',

   # Info for InstallerWindowIcon which is "Filename for a custom window icon in PNG format for the Installer
   # application.
   # Used on Windows and Linux, no functionality on macOS."
   'CONFIG_INSTALLER_WINDOW_ICON'     : capitalisedProjectName + 'Logo.png',
   'CONFIG_INSTALLER_WINDOW_ICON_DIR' : 'images',

   # Full path of file containing full GPL v3 license text
   'CONFIG_LICENSE_TEXT_PATH' : join_paths(meson.current_source_dir(), filesToInstall_license),

   # Some installers/package formats want a one-line description
   'CONFIG_DESCRIPTION_STRING' : 'Open source beer brewing software',

   # Some installers, eg NSIS on Windows, want a brief copyright string
   'CONFIG_COPYRIGHT_STRING' : 'Copyright 2009-2026.  Distributed under the terms of the GNU General Public License (version 3).',

   # Installers often want the name of the organisation supplying the product, so we need something to put there
   'CONFIG_ORGANIZATION_NAME' : 'The ' + capitalisedProjectName + ' Team',

   # Similarly, installers often want a URL link.  We also use this in the program, to tell users where to get support.
   'CONFIG_GITHUB_URL' : 'https://github.com/' + capitalisedProjectName + '/' + projectName,
   'CONFIG_WEBSITE_URL' : 'https://www.' + domain + '/',
   # Online user manual (for the latest release), published to GitHub Pages by .github/workflows/manual.yml.  If the
   # repository's Pages site has a custom domain (eg manual.brewtarget.beer), GitHub redirects this URL to it, so we
   # don't need to know about that here.
   'CONFIG_MANUAL_URL' : 'https://' + projectName + '.github.io/' + projectName + '/',
   'CONFIG_ORGANIZATION_DOMAIN' : domain,
   # We need reverse domain name notation for building flatpaks
   'CONFIG_ORGANIZATION_REVERSE_DOMAIN' : reverseDomain,
   'CONFIG_APPLICATION_ID' : applicationId,

   #
   # Version of the KDE Platform and SDK (which give us Qt) to use for building the Flatpak.  This is needed both in the
   # Flatpak manifest (see packaging/linux/flatpackManifest.in.yml) and in the script that installs the Platform and SDK
   # before the build (see scripts/btContainerApps.py), so we set it here, and only here, to ensure they always match.
   #
   # Flatpak has no way of saying "use the latest version", so we have to update this by hand from time to time.  When
   # there is a newer version, Flatpak Linter (which we run as part of the Flatpak build) gives a warning, but not an
   # error: "runtime-update-available-to-org.kde.Platform-...".
   #
   # NB: For the moment, we need to ignore that warning and stay on 6.11.  As of 25 December 2026, the 6.12 versions of
   # the KDE Platform and SDK on Flathub (published 24 December 2026) do not have any of the Qt libraries in them, so our
   # build fails with 'Dependency "qt6" not found'.  See https://github.com/flatpark/flatpark/issues/2456.  This is
   # presumably a mistake that will be corrected.  To check whether it has been, install the SDK and look for Qt in it:
   #    flatpak --user install org.kde.Sdk//6.12
   #    flatpak run --command=sh org.kde.Sdk//6.12 -c 'find /usr/lib -name "libQt6Core.so*"'
   #
   'CONFIG_FLATPAK_KDE_VERSION' : '6.11',

   #
   # On Windows and Mac, the external packaging step (managed by the `bt` build tool script) needs to know about all the
   # non-Qt shared libraries on which we depend.
   #
   # Meson only allows you to directly export strings and ints, not lists.  So, we do a bit of a hack to convert the
   # list to a string that will, in the TOML format file that we care about, be interpreted as a list.  This isn't
   # strictly correct when the list is empty, but we hereby assert that it never will be, so it doesn't matter.
   #
   'CONFIG_SHARED_LIBRARY_PATHS' : '["' + '", "'.join(sharedLibraryPaths) + '"]',

   # This is used by the Doxygen configuration file (see docs/Doxyfile.meson.in)
   'CONFIG_BUILD_DIR' : meson.project_build_root(),

   # This is used by some of the unit tests for test data
   'CONFIG_TEST_DATA_DIR' : join_paths(meson.current_source_dir(), 'testData')
}

# We need to set TargetDir in config.xml for the Qt IFW installer
if host_machine.system() == 'linux'
   exportedVariables += {
      'CONFIG_TARGET_INSTALL_DIR' : '/'
   }
endif

#
# Export the name/location of the desktop icon (which, on Windows, is also the same icon for the installer) for the
# packaging scripts.
#
if host_machine.system() == 'windows'
   exportedVariables += {
      'CONFIG_INSTALLER_APPLICATION_ICON_PATH' : join_paths(meson.current_source_dir(), 'win', capitalisedProjectName + 'Icon_96.ico'),
   }
elif host_machine.system() == 'darwin'
   exportedVariables += {
      'CONFIG_INSTALLER_APPLICATION_ICON'      : capitalisedProjectName + 'Icon.icns',
   }
endif

#=======================================================================================================================
#===================================== Generate config.h etc from config.h.in etc ======================================
#=======================================================================================================================

#
# First we inject build-system variables into the source code.  This saves defining certain things twice - in this file
# and in a C++ source code file.  It also makes it easier for Brewken and Brewtarget to share code, because there are
# fewer places where the application name is hard-coded.
#
# Taking src/config.h.in as input, we generate (in the build subdirectory only) config.h.
#
# All variables written as "@VAR@" in src/config.h.in (input file) will be replaced in config.h (output file) by the
# value of VAR in the configuration_data dictionary we define here.
#
configure_file(input  : 'src/config.h.in',
               output : 'config.h',
               configuration : exportedVariables,
               install : false)

#
# Next we make build-system variables available to the `bt` build helper Python script by injecting them into a TOML
# file.
#
configure_file(input  : 'packaging/config.toml.in',
               output : 'config.toml',
               configuration : exportedVariables,
               install : false)

#
# We also want to inject build-system variables into various platform-specific packaging scripts, control files and so
# on.
#
# .:TBD:. We want the generated files inside the 'packaging' subtree of the the build directory.  Currently, that gets
# done by the bt script.  It would be nice to have Meson put the file in the right place from the get go, but, AFAICT,
# this is not particularly easy and is a bit "against the grain" of how Meson is designed.
#
if host_machine.system() == 'linux'
   #
   # Linux: Desktop Entry (.desktop) file (see https://specifications.freedesktop.org/desktop-entry/latest/)
   #
   # According to https://specifications.freedesktop.org/desktop-entry/latest/file-naming.html, the name should follow
   # the "reverse DNS" convention.  A lot of applications do not follow this convention (as you can probably see on your
   # own system by looking in /usr/share/applications), but it's required for Flatpak, so we might as well get it right.
   #
   filesToInstall_desktop = applicationId + '.desktop'
   configure_file(input  : 'linux/desktop.in',
                  output : filesToInstall_desktop,
                  configuration : exportedVariables,
                  install : true,
                  install_dir : installSubDir_applications)
   #
   # Linux: MetaInfo file -- see https://www.freedesktop.org/software/appstream/docs/chap-Quickstart.html
   #
   filesToInstall_metainfo = applicationId + '.metainfo.xml'
   configure_file(input  : 'linux/metainfo.in.xml',
                  output : filesToInstall_metainfo,
                  configuration : exportedVariables,
                  install : true,
                  install_dir : installSubDir_metaInfo)
   #
   # Linux: Debian Binary package control file
   #
   configure_file(input  : 'packaging/linux/control.in',
                  output : 'control',
                  configuration : exportedVariables,
                  install : false)
   #
   # Linux: RPM binary package spec file
   #
   configure_file(input  : 'packaging/linux/rpm.spec.in',
                  output : 'rpm.spec',
                  configuration : exportedVariables,
                  install : false)
   #
   # Linux: Flatpak manifest.  NB: This gets renamed by scripts/btContainerApps.py:doFlatpak()
   #
   configure_file(input  : 'packaging/linux/flatpackManifest.in.yml',
                  output : 'flatpackManifest.yml',
                  configuration : exportedVariables,
                  install : false)
   #
   # Linux: Snap project file
   #
   configure_file(input  : 'packaging/linux/snapcraft.in.yaml',
                  output : 'snapcraft.yaml',
                  configuration : exportedVariables,
                  install : false)
elif host_machine.system() == 'windows'
   #
   # Windows: NSIS installer script
   #
   configure_file(input  : 'packaging/windows/NsisInstallerScript.nsi.in',
                  output : 'NsisInstallerScript.nsi',
                  configuration : exportedVariables,
                  install : false)
elif host_machine.system() == 'darwin'
   #
   # Mac: Information Property List file
   #
   configure_file(input  : 'packaging/darwin/Info.plist.in',
                  output : 'Info.plist',
                  configuration : exportedVariables,
                  install : false)
endif

#=======================================================================================================================
#========================================= Generate manpage for Linux and Mac ==========================================
#=======================================================================================================================
if host_machine.system() == 'linux' or host_machine.system() == 'darwin'
   message('Generating man page')
   #
   # On Linux (and TBD Mac) we inject build system variables into the markdown text that will be used to generate the
   # man page for the application.
   #
   manPageMarkdown = configure_file(input  : 'docs/manpage.1.md.in',
                                    output : 'manpage.1.md',
                                    configuration : exportedVariables,
                                    install : false)

   #
   # Now we take that markdown-with-injected-variables and generate a man page from it using the pandoc utility.
   #
   # We use Meson's configure_file() command again here, but this time to wrap pandoc, which means we can use Meson file
   # objects.  Note that, although configure_file() can take stdout and turn it into the 'output' file, I have yet to
   # find a way to have it pass the contents of the 'input' file to the command as stdin.  However, it can pass the name
   # of the input file via '@INPUT@', and this is all we need in this instance.
   #
   # The pandoc options we use are:
   #    --verbose      = give verbose debugging output (though currently this does not have much effect)
   #    -t man         = generate output in man format
   #    -s             = generate a complete man page (rather than just some text in man format)
   #    -o <filename>  = specifies the output file
   #
   # Note that, although man pages are frequently compressed, the exact compression mechanism is distro-specific, so
   # Meson now considers such compression outside the scope of the build system.  (We therefore do it in the bt build
   # tool script.)
   #
   # TODO: For the moment we are only producing an English man page.  It would not be huge effort to produce them for
   # non-English locales, so we should do that at some point.
   #
   generatedManPage = configure_file(
      input: manPageMarkdown,
      output: projectName + '.1',
      capture : true,
      command: ['pandoc', '@INPUT@', '--verbose', '-t', 'man', '-s'],
   )
   install_man(generatedManPage)
endif

#=======================================================================================================================
#================================================= Generate user manual ================================================
#=======================================================================================================================
#
# The user manual is written in AsciiDoc (in docs/manual) and we use Asciidoctor PDF to turn it into a PDF that we ship
# with the software.  (The HTML version for the web is built separately, by .github/workflows/manual.yml.)
#
# Asciidoctor PDF is a Ruby program, so not every build environment will have it.  If it is not found, we just build
# without the PDF manual, and About > Manual in the program falls back to opening the online version.
#
# There is one manual per language, each in its own directory (docs/manual/en, docs/manual/fr, docs/manual/pt-BR, etc),
# giving manual-en.pdf, manual-fr.pdf, manual-pt-BR.pdf, etc.  About > Manual opens the one for the current language if
# there is one, otherwise the English one.  Portuguese (Portugal) currently uses the Brazilian Portuguese manual.
#
# The attributes we pass in on the command line override the defaults at the top of each language's book.adoc.
#
# Meson can't glob, so, if you add a new chapter, add it to manualFiles so that edits to it trigger a rebuild.
# (Changing just an image will not trigger a rebuild; touch book.adoc or do a clean build.)
#
asciidoctorPdf = find_program('asciidoctor-pdf', required : false)
if asciidoctorPdf.found()
   message('Generating PDF user manual with', asciidoctorPdf.full_path())
   # Each language has the same files, so we only need to list them once
   manualFiles = [
      'README.adoc',
      'chapters/01.adoc',
      'chapters/02.adoc',
      'chapters/03.adoc',
      'chapters/04.adoc',
      'chapters/05.adoc',
      'chapters/appendix-calculations.adoc',
      'license.adoc',
   ]
   foreach manualLanguage : ['en', 'fr', 'pt-BR']
      manualSources = []
      foreach manualFile : manualFiles
         manualSources += files('docs/manual' / manualLanguage / manualFile)
      endforeach
      custom_target('manual-' + manualLanguage,
                    input        : files('docs/manual' / manualLanguage / 'book.adoc'),
                    output       : 'manual-' + manualLanguage + '.pdf',
                    depend_files : manualSources,
                    command      : [asciidoctorPdf,
                                    '--attribute', 'app-name=' + capitalisedProjectName,
                                    '--attribute', 'app-version=' + meson.project_version(),
                                    '--attribute', 'app-github-url=' + exportedVariables['CONFIG_GITHUB_URL'],
                                    '--attribute', 'app-logo=' + (meson.current_source_dir() / 'images' / projectName + '.svg'),
                                    '--out-file', '@OUTPUT@',
                                    '@INPUT@'],
                    build_by_default : true,
                    install          : true,
                    # NB: We put the manual with the data files rather than in installSubDir_doc because (a) the
                    # program can find it via Application::getResourceDir() and (b) some Linux distros and container
                    # images strip /usr/share/doc.
                    install_dir      : installSubDir_data + '/manual')
   endforeach
else
   warning('asciidoctor-pdf not found - continuing without PDF user manual')
endif

#=======================================================================================================================
#======================= Install files that we ship with the software (sounds, default DB, etc) ========================
#=======================================================================================================================
# Note that we'll get a bunch of stuff in the meson logs about 'Failed to guess install tag' but this is entirely
# harmless as we are not using tags.
install_data(filesToInstall_data,   install_dir : installSubDir_data)
install_data(filesToInstall_docs,   install_dir : installSubDir_doc)
install_data(filesToInstall_sounds, install_dir : installSubDir_data + '/sounds')
if host_machine.system() == 'linux'
   # Install the icons
   # Per https://specifications.freedesktop.org/icon-theme-spec/icon-theme-spec-latest.html#install_icons, "installing a
   # svg icon in $prefix/share/icons/hicolor/scalable/apps means most desktops will have one icon that works for all
   # sizes".
   install_data(filesToInstall_icons, install_dir : installSubDir_icons + '/hicolor/scalable/apps/')

   # Install friendly-format change log aka release notes
   # Note that lintian does not like having a file called CHANGES.markdown in the doc directory, as it thinks it is a
   # misnamed changelog.Debian.gz (even when changelog.Debian.gz is also present!) so you get a
   # wrong-name-for-upstream-changelog warning.
   # The simplest way round this is to rename CHANGES.markdown to ReleaseNotes.markdown
   install_data(filesToInstall_changeLogUncompressed, rename : 'ReleaseNotes.markdown', install_dir : installSubDir_doc)

   # Debian packages need to have the copyright file in a particular place (/usr/share/doc/PACKAGE/copyright)
   # RPM packages don't like having duplicate files in the same directory (eg copyright and COPYRIGHT with same
   # contents).  So the simplest thing is to rename COPYRIGHT to copyright for both.
   install_data(filesToInstall_copyright, rename : 'copyright', install_dir : installSubDir_doc)

else
   #----------- Windows and Mac -----------
   install_data(filesToInstall_copyright, install_dir : installSubDir_doc)
endif

if host_machine.system() == 'darwin'
   # Desktop icon
   install_data(filesToInstall_macIcons, install_dir : installSubDir_data)
elif host_machine.system() == 'windows'
   # TBD: Not sure whether this is the right place to put the icon on Windows
   install_data(filesToInstall_windowsIcon, install_dir : installSubDir_data)
endif

#=======================================================================================================================
#========================================== Linker-specific settings & flags ===========================================
#=======================================================================================================================
#
# We can put additional arguments in a platform-specific dictionary that can be passed to any Meson function via the
# special 'kwargs' argument (provided there is no overlap between arguments specified directly in the function call and
# those included in the dictionary).
#
runpath = ''
if host_machine.system() == 'darwin'
   #
   # On MacOS, there are some extra linker flags to tell the OS where to look for shared libraries that we ship in the
   # app bundle.  These are passed in via the install_rpath parameter on Meson's `executable` function.
   #
   # See comments in the `bt` build tool script for more on where/how MacOS searches for shared libraries.
   #
   platformSpecificArgs = {'install_rpath': '@executable_path/../Frameworks'}
   runpath = '@executable_path/../Frameworks'
elif host_machine.system() == 'linux'
   #
   # On Linux we need different settings for RUNPATH, depending on the packaging.  Specifially AppImage needs it set to
   # a relative path, but Debian package require RPATH and RUNPATH not to be set, otherwise you'll get a
   # relative-library-search-path error (see https://lintian.debian.org/tags/relative-library-search-path.html).
   #
   # So, instead of trying to set the install_rpath parameter here, we leave things at the default (which is fine for
   # most things) and then modify it post-build for AppImages -- see scripts/btContainerApps.py
   #
   # As an aside, to note if we ever do need to set install_rpath on Linux, NOTE that Meson does things in two stages
   # when you specify install_rpath:
   #    - After running `meson compile`, the executable in the build directory will have a placeholder
   #      RUNPATH ('XXXXXXXXXXXXXXXXX' or similar)
   #    - After running `meson install`, in the installed executable, this placeholder value will be
   #      replaced by the actual value you specified
   #
   platformSpecificArgs = {}
else
   platformSpecificArgs = {}
endif

#=======================================================================================================================
#===================================================== Main builds =====================================================
#=======================================================================================================================
#
# To keep things simple, we share almost all code between the actual executable and the unit test runner.  However, we
# don't want to compile everything twice.  So, as a trick we compile into a static library everything except the code
# that differs between actual executable and unit test runner, then this library is linked into both programs.
#
# Note however that you cannot put generatedFromQrc in the static_library as it doesn't work there.
#
# The `win_subsystem : 'windows'` option only affects Windows builds (and is ignored on other platforms).  It prevents a
# console window opening (to display stdout) when you run the program.  We don't specify it for the unit test runner as
# that is a console-only program!
#
commonCodeStaticLib = static_library('common_code',
                                     commonSourceFiles, generatedFromUi, generatedFromMoc, translations,
                                     include_directories : includeDirs,
                                     dependencies: commonDependencies,
                                     install : false)

mainExecutable = executable(mainExecutableTargetName,
                            applicationMainSourceFile,
                            generatedFromQrc,
                            include_directories : includeDirs,
                            dependencies : mainExeDependencies,
                            link_with : commonCodeStaticLib,
                            kwargs : platformSpecificArgs,
                            install : true,
                            win_subsystem : 'windows')

testRunner = executable(testRunnerTargetName,
                        unitTestExtraSourceFiles,
                        generatedFromQrc,
                        generatedFromUi,
                        generatedFromMocForUnitTests,
                        include_directories : includeDirs,
                        dependencies : testRunnerDependencies,
                        link_with : commonCodeStaticLib,
                        install : false)

#=======================================================================================================================
#===================================================== Unit Tests ======================================================
#=======================================================================================================================
#
# Each test is a separate run of the test runner, so gets its own fresh database etc.  The first argument to the test
# runner is the test class; the second is the test function.  See comment in src/unitTests/TestRegistry.h for more
# details.  Tests are grouped into suites, so you can run, eg, just the serialization tests with:
#    meson test --suite serialization
#
test('Test integer sizes'                    , testRunner, args : ['CoreTests', 'pstdintTest'                                ], suite : 'core')
test('Test NamedParameterBundle'             , testRunner, args : ['CoreTests', 'testNamedParameterBundle'                   ], suite : 'core')
test('Test type lookups'                     , testRunner, args : ['CoreTests', 'testTypeLookups'                            ], suite : 'core')
test('Test MultiVector'                      , testRunner, args : ['CoreTests', 'testMultiVector'                            ], suite : 'core')
# Need a bit longer than the default 30 second timeout for the log rotation test on some platforms
test('Test log rotation'                     , testRunner, args : ['CoreTests', 'testLogRotation'                            ], suite : 'core', timeout : 60)
test('Test SRM to display color'             , testRunner, args : ['CoreTests', 'testSrmToDisplayColor'                      ], suite : 'core')
test('Test setters ignore rounding errors'   , testRunner, args : ['CoreTests', 'testSettersIgnoreRoundingErrors'            ], suite : 'core')
test('Test DB upgrade from Brewtarget 2.3.1' , testRunner, args : ['DatabaseTests', 'testUpgradeBrewtarget231Database'       ], suite : 'database')
test('Test locking and sharing'              , testRunner, args : ['DatabaseTests', 'testLockingAndSharing'                  ], suite : 'database')
test('Test automatic recipe versioning'      , testRunner, args : ['DatabaseTests', 'testAutomaticVersioning'                ], suite : 'database')
test('Test hard delete cache consistency'    , testRunner, args : ['DatabaseTests', 'testHardDeleteKeepsCacheWhenRowRemains' ], suite : 'database')
test('Test nested DB transactions'           , testRunner, args : ['DatabaseTests', 'testNestedTransactions'                 ], suite : 'database')
test('Test DB rollback of objects'           , testRunner, args : ['DatabaseTests', 'testOnRollback'                         ], suite : 'database')
test('Test failed DB writes'                 , testRunner, args : ['DatabaseTests', 'testFailedWrites'                       ], suite : 'database')
test('Test failed default content tidy-up'   , testRunner, args : ['DatabaseTests', 'testFailedDefaultContentTidyUp'         ], suite : 'database')
test('Test fill in missing details'          , testRunner, args : ['DatabaseTests', 'testFillInMissingDetails'               ], suite : 'database')
test('Test copy to new DB'                   , testRunner, args : ['DatabaseTests', 'testCopyToNewDatabase'                  ], suite : 'database', timeout : 60)
test('Test failed copy to new DB'            , testRunner, args : ['DatabaseTests', 'testFailedCopyToNewDatabase'            ], suite : 'database')
test('Test PostgreSQL permission check'      , testRunner, args : ['DatabaseTests', 'testCanCreateTables'                    ], suite : 'database')
test('Test PostgreSQL upgrade'               , testRunner, args : ['DatabaseTests', 'testUpgradePostgreSql'                  ], suite : 'database', timeout : 120)
test('Test merge water profiles'             , testRunner, args : ['MergeTests', 'testWater'                                 ], suite : 'database')
test('Test merge ingredients'                , testRunner, args : ['MergeTests', 'testIngredient'                            ], suite : 'database')
test('Test merge brewed recipe'              , testRunner, args : ['MergeTests', 'testBrewedRecipe'                          ], suite : 'database')
test('Test merge locked'                     , testRunner, args : ['MergeTests', 'testLocked'                                ], suite : 'database')
test('Test merge kept-in-sync mash'          , testRunner, args : ['MergeTests', 'testKeptInSyncMash'                        ], suite : 'database')
test('Test merge which to keep'              , testRunner, args : ['MergeTests', 'testWhichToKeep'                           ], suite : 'database')
test('Test merge failed DB write'            , testRunner, args : ['MergeTests', 'testFailedWrite'                           ], suite : 'database')
test('Test merge differences'                , testRunner, args : ['MergeTests', 'testDifferences'                           ], suite : 'database')
test('Test merge linked fields'              , testRunner, args : ['MergeTests', 'testLinkedFields'                          ], suite : 'database')
test('Test merge choices'                    , testRunner, args : ['MergeTests', 'testChoices'                               ], suite : 'database')
test('Test merge table model'                , testRunner, args : ['MergeTests', 'testTableModel'                            ], suite : 'database')
test('Test merge dialog'                     , testRunner, args : ['MergeTests', 'testDialog'                                ], suite : 'database')
test('Test mash auto strike water'           , testRunner, args : ['MashAutoAdjusterTests', 'testStrikeWater'                ], suite : 'mash')
test('Test mash auto fixed values'           , testRunner, args : ['MashAutoAdjusterTests', 'testFixedValues'                ], suite : 'mash')
test('Test mash auto step infusions'         , testRunner, args : ['MashAutoAdjusterTests', 'testStepInfusions'              ], suite : 'mash')
test('Test mash auto decoction'              , testRunner, args : ['MashAutoAdjusterTests', 'testDecoction'                  ], suite : 'mash')
test('Test mash auto sparge'                 , testRunner, args : ['MashAutoAdjusterTests', 'testSparge'                     ], suite : 'mash')
test('Test mash auto no sparge'              , testRunner, args : ['MashAutoAdjusterTests', 'testNoSparge'                   ], suite : 'mash')
test('Test mash auto souring'                , testRunner, args : ['MashAutoAdjusterTests', 'testSouring'                    ], suite : 'mash')
test('Test mash auto errors and warnings'    , testRunner, args : ['MashAutoAdjusterTests', 'testErrorsAndWarnings'          ], suite : 'mash')
test('Test mash auto sensible temperatures'  , testRunner, args : ['MashAutoAdjusterTests', 'testSensibleTemperatures'       ], suite : 'mash')
test('Test mash auto check'                  , testRunner, args : ['MashAutoAdjusterTests', 'testCheck'                      ], suite : 'mash')
test('Test mash auto rounded values'         , testRunner, args : ['MashAutoAdjusterTests', 'testRoundedValues'              ], suite : 'mash')
test('Test mash auto with recipe'            , testRunner, args : ['MashAutoAdjusterTests', 'testWithRecipe'                 ], suite : 'mash')
test('Test strike water suggestion'          , testRunner, args : ['MashAutoAdjusterTests', 'testStrikeWaterSuggestion'      ], suite : 'mash')
test('Test mash auto example profiles'       , testRunner, args : ['MashAutoAdjusterTests', 'testExampleProfiles'            ], suite : 'mash')
test('Test mash auto adjust'                 , testRunner, args : ['MashAutoAdjusterTests', 'testAutoAdjust'                 ], suite : 'mash')
test('Test mash auto volumes'                , testRunner, args : ['MashAutoAdjusterTests', 'testVolumes'                    ], suite : 'mash')
test('Test mash auto affects adjustment'     , testRunner, args : ['MashAutoAdjusterTests', 'testAffectsAdjustment'          ], suite : 'mash')
test('Test mash auto step changes'           , testRunner, args : ['MashAutoAdjusterTests', 'testStepChangesAutoAdjust'      ], suite : 'mash')
test('Test mash auto undo'                   , testRunner, args : ['MashAutoAdjusterTests', 'testUndo'                       ], suite : 'mash')
test('Test mash fermentability paper'        , testRunner, args : ['MashFermentabilityTests', 'testReproducesPaper'          ], suite : 'mash')
test('Test mash fermentability temp and time', testRunner, args : ['MashFermentabilityTests', 'testTemperatureAndTime'       ], suite : 'mash')
test('Test mash fermentability profile'      , testRunner, args : ['MashFermentabilityTests', 'testBuildProfile'             ], suite : 'mash')
test('Test mash fermentability step mashes'  , testRunner, args : ['MashFermentabilityTests', 'testStepMashes'               ], suite : 'mash')
test('Test mash fermentability continuity'   , testRunner, args : ['MashFermentabilityTests', 'testNoDiscontinuities'        ], suite : 'mash')
test('Test mash fermentability enzymes'      , testRunner, args : ['MashFermentabilityTests', 'testEnzymeLevels'             ], suite : 'mash')
test('Test mash fermentability limits'       , testRunner, args : ['MashFermentabilityTests', 'testLimits'                   ], suite : 'mash')
test('Test water auto salt chemistry'        , testRunner, args : ['WaterAutoAdjusterTests', 'testSaltChemistry'             ], suite : 'water')
test('Test water auto exact amounts'         , testRunner, args : ['WaterAutoAdjusterTests', 'testExactAmounts'              ], suite : 'water')
test('Test water auto default salts'         , testRunner, args : ['WaterAutoAdjusterTests', 'testDefaultSalts'              ], suite : 'water')
test('Test water auto base water and fixed'  , testRunner, args : ['WaterAutoAdjusterTests', 'testBaseWaterAndFixedAdditions'], suite : 'water')
test('Test water auto unreachable target'    , testRunner, args : ['WaterAutoAdjusterTests', 'testUnreachableTarget'         ], suite : 'water')
test('Test water auto minimum addition'      , testRunner, args : ['WaterAutoAdjusterTests', 'testMinimumAddition'           ], suite : 'water')
test('Test water auto errors'                , testRunner, args : ['WaterAutoAdjusterTests', 'testErrors'                    ], suite : 'water')
test('Test water auto acid chemistry'        , testRunner, args : ['WaterAutoAdjusterTests', 'testAcidChemistry'             ], suite : 'water')
test('Test water auto mash pH'               , testRunner, args : ['WaterAutoAdjusterTests', 'testMashPh'                    ], suite : 'water')
test('Test water auto separate mash pH'      , testRunner, args : ['WaterAutoAdjusterTests', 'testMashPhTreatedSeparately'   ], suite : 'water')
test('Test water auto acid amounts'          , testRunner, args : ['WaterAutoAdjusterTests', 'testAcidAmounts'               ], suite : 'water')
test('Test water auto undo and keep in sync' , testRunner, args : ['WaterAutoAdjusterTests', 'testRecipeUndoAndKeepInSync'   ], suite : 'water')
test('Test water auto suggested target pH'   , testRunner, args : ['WaterAutoAdjusterTests', 'testSuggestedTargetMashPh'     ], suite : 'water')
test('Test water auto kettle souring acid'   , testRunner, args : ['WaterAutoAdjusterTests', 'testKettleSouringAcid'         ], suite : 'water')
test('Test top-up water in water profile'    , testRunner, args : ['WaterAutoAdjusterTests', 'testTopUpWater'                ], suite : 'water')
test('Test water profile without a mash'     , testRunner, args : ['WaterAutoAdjusterTests', 'testNoMash'                    ], suite : 'water')
test('Test water auto later stage agents'    , testRunner, args : ['WaterAutoAdjusterTests', 'testLaterStageWaterAgents'     ], suite : 'water')
test('Test water auto example profiles'      , testRunner, args : ['WaterAutoAdjusterTests', 'testExampleProfiles'           ], suite : 'water')
test('Test unit conversions'                 , testRunner, args : ['MeasurementTests', 'testUnitConversions'                 ], suite : 'measurement')
test('Test unit inverses'                    , testRunner, args : ['MeasurementTests', 'testUnitInverses'                    ], suite : 'measurement')
test('Test units against references'         , testRunner, args : ['MeasurementTests', 'testUnitsAgainstReferences'          ], suite : 'measurement')
test('Test unit names match factors'         , testRunner, args : ['MeasurementTests', 'testUnitNamesMatchFactors'           ], suite : 'measurement')
test('Test display and reread'               , testRunner, args : ['MeasurementTests', 'testDisplayAndReread'                ], suite : 'measurement')
test('Test low diastatic power'              , testRunner, args : ['MeasurementTests', 'testLowDiastaticPower'               ], suite : 'measurement')
test('Test typical amounts are readable'     , testRunner, args : ['MeasurementTests', 'testTypicalAmountsAreReadable'       ], suite : 'measurement')
test('Test volume per mass display'          , testRunner, args : ['MeasurementTests', 'testVolumePerMassDisplay'            ], suite : 'measurement')
test('Test unit sizes in unit systems'       , testRunner, args : ['MeasurementTests', 'testUnitsAreSmallestToLargest'       ], suite : 'measurement')
test('Test number display and parsing'       , testRunner, args : ['MeasurementTests', 'testNumberDisplayAndParsing'         ], suite : 'measurement')
test('Test input that is not a number'       , testRunner, args : ['MeasurementTests', 'testInputThatIsNotANumber'           ], suite : 'measurement')
test('Test finding numbers in user input'    , testRunner, args : ['MeasurementTests', 'testFindNumber'                      ], suite : 'measurement')
test('Test parsing of amounts'               , testRunner, args : ['MeasurementTests', 'testAmountParsing'                   ], suite : 'measurement')
test('Test that unit names are unique'       , testRunner, args : ['MeasurementTests', 'testUnitNamesAreUnique'              ], suite : 'measurement')
test('Test correction of user input'         , testRunner, args : ['MeasurementTests', 'testInputCorrection'                 ], suite : 'measurement')
test('Test US versus Imperial units'         , testRunner, args : ['MeasurementTests', 'testUsVersusImperial'                ], suite : 'measurement')
test('Test translated unit names'            , testRunner, args : ['MeasurementTests', 'testTranslatedUnitNames'             ], suite : 'measurement')
test('Test names in middle of sentences'     , testRunner, args : ['MeasurementTests', 'testNameForMidSentence'              ], suite : 'measurement')
test('Test algorithms'                       , testRunner, args : ['MeasurementTests', 'testAlgorithms'                      ], suite : 'measurement')
test('Test refractometer'                    , testRunner, args : ['MeasurementTests', 'testRefractometer'                   ], suite : 'measurement')
test('Test Plato and Brix'                   , testRunner, args : ['MeasurementTests', 'testPlatoAndBrix'                    ], suite : 'measurement')
test('Test water density'                    , testRunner, args : ['MeasurementTests', 'testWaterDensity'                    ], suite : 'measurement')
test('Test wort composition'                 , testRunner, args : ['MeasurementTests', 'testWortComposition'                 ], suite : 'measurement')
test('Test priming'                          , testRunner, args : ['MeasurementTests', 'testPriming'                         ], suite : 'measurement')
test('Test percentage decimal places'        , testRunner, args : ['MeasurementTests', 'testPercentageDecimalPlaces'         ], suite : 'measurement')
test('Test currency amount'                  , testRunner, args : ['MeasurementTests', 'testCurrencyAmount'                  ], suite : 'measurement')
test('Test dimensionless decimal places'     , testRunner, args : ['MeasurementTests', 'testDimensionlessDecimalPlaces'      ], suite : 'measurement')
test('Test model comparison'                 , testRunner, args : ['ModelPropertyTests', 'testComparison'                    ], suite : 'model')
test('Test model merging'                    , testRunner, args : ['ModelPropertyTests', 'testMerging'                       ], suite : 'model')
test('Test model copying'                    , testRunner, args : ['ModelPropertyTests', 'testCopying'                       ], suite : 'model')
test('Test model database round trip'        , testRunner, args : ['ModelPropertyTests', 'testDatabase'                      ], suite : 'model')
test('Test model dotBeer round trip'         , testRunner, args : ['ModelPropertyTests', 'testDotBeerRoundTrip'              ], suite : 'model')
test('Test model BeerJSON round trip'        , testRunner, args : ['ModelPropertyTests', 'testBeerJsonRoundTrip'             ], suite : 'model')
test('Test settings migration to strings'    , testRunner, args : ['PersistentSettingsTests', 'testMigrateNumbersToStrings'  ], suite : 'settings')
test('Test volume per mass scales update'    , testRunner, args : ['PersistentSettingsTests', 'testVolumePerMassScalesUpdate'], suite : 'settings')
test('Test settings migration only once'     , testRunner, args : ['PersistentSettingsTests', 'testMigrateOnlyOnce'          ], suite : 'settings')
test('Test migration of units for fields'    , testRunner, args : ['PersistentSettingsTests', 'testMigrateUnitsForFields'    ], suite : 'settings')
test('Test migrating renamed fields'         , testRunner, args : ['PersistentSettingsTests', 'testMigrateRenamedFields'     ], suite : 'settings')
test('Test DB type and date format'          , testRunner, args : ['PersistentSettingsTests', 'testDatabaseTypeAndDateFormat'], suite : 'settings')
test('Test units for fields'                 , testRunner, args : ['PersistentSettingsTests', 'testUnitsForFields'           ], suite : 'settings')
test('Test settings in other locales'        , testRunner, args : ['PersistentSettingsTests', 'testNumbersInOtherLocales'    ], suite : 'settings')
test('Test main window shortcuts'            , testRunner, args : ['MainWindowTests', 'testShortcuts'                        ], suite : 'ui')
test('Test main window menu letters'         , testRunner, args : ['MainWindowTests', 'testMenuLetters'                      ], suite : 'ui')
test('Test pitch rate calculator'            , testRunner, args : ['MainWindowTests', 'testPitchRateCalculator'              ], suite : 'ui')
test('Test merge on water tab'               , testRunner, args : ['MainWindowTests', 'testMergeOnWaterTab'                  ], suite : 'ui')
test('Test merge with editors open'          , testRunner, args : ['MainWindowTests', 'testMergeWithEditors'                 ], suite : 'ui')
test('Test colors in brew log'               , testRunner, args : ['MainWindowTests', 'testBrewLogColors'                    ], suite : 'ui')
test('Test option combo boxes show settings' , testRunner, args : ['OptionDialogTests', 'testComboBoxesShowSettings'         ], suite : 'settings')
test('Test option combo box choices'         , testRunner, args : ['OptionDialogTests', 'testComboBoxChoices'                ], suite : 'settings')
test('Test option dialog language'           , testRunner, args : ['OptionDialogTests', 'testLanguage'                       ], suite : 'settings')
test('Test canonical Portuguese language codes', testRunner, args : ['LocalizationTests', 'testCanonicalPortugueseCodes'     ], suite : 'settings')
test('Test Portuguese language selection'    , testRunner, args : ['LocalizationTests', 'testPortugueseLanguageSelection'    ], suite : 'settings')
test('Test recipe calculations - all grain'  , testRunner, args : ['RecipeCalcTests', 'recipeCalcTest_allGrain'              ], suite : 'recipe')
test('Test post boil loss OG'                , testRunner, args : ['RecipeCalcTests', 'postBoilLossOgTest'                   ], suite : 'recipe')
test('Test default recipe calculations'      , testRunner, args : ['RecipeCalcTests', 'testDefaultRecipes'                   ], suite : 'recipe', timeout : 120)
test('Test boil addition timing'             , testRunner, args : ['RecipeCalcTests', 'testBoilAdditionTiming'               ], suite : 'recipe')
test('Test boil steps without temperatures'  , testRunner, args : ['RecipeCalcTests', 'testBoilStepsWithoutTemperatures'     ], suite : 'recipe')
test('Test boil step phases'                 , testRunner, args : ['RecipeCalcTests', 'testBoilStepPhases'                   ], suite : 'recipe')
test('Test boil changes recalculate'         , testRunner, args : ['RecipeCalcTests', 'testBoilChangesRecalculate'           ], suite : 'recipe')
test('Test post-boil IBUs'                   , testRunner, args : ['RecipeCalcTests', 'testPostBoilIbus'                     ], suite : 'recipe')
test('Test post-boil ramp time'              , testRunner, args : ['RecipeCalcTests', 'testPostBoilRampTime'                 ], suite : 'recipe')
test('Test IBU formulas'                     , testRunner, args : ['RecipeCalcTests', 'testIbuFormulas'                      ], suite : 'recipe')
test('Test IBU utilization tables'           , testRunner, args : ['RecipeCalcTests', 'testUtilizationTable'                 ], suite : 'recipe')
test('Test Mosher and Burch interpolation'   , testRunner, args : ['RecipeCalcTests', 'testMosherBurchInterpolation'         ], suite : 'recipe')
test('Test IBU input ranges'                 , testRunner, args : ['RecipeCalcTests', 'testIbuInputRanges'                   ], suite : 'recipe')
test('Test kettle souring'                   , testRunner, args : ['RecipeCalcTests', 'testKettleSouring'                    ], suite : 'recipe')
test('Test inventory'                        , testRunner, args : ['RecipeCalcTests', 'testInventory'                        ], suite : 'recipe')
test('Test stock check'                      , testRunner, args : ['RecipeCalcTests', 'testStockCheck'                       ], suite : 'recipe')
test('Test brew-ready beers'                 , testRunner, args : ['RecipeCalcTests', 'testBrewReadyBeers'                   ], suite : 'recipe')
test('Test yeast packet stock'               , testRunner, args : ['RecipeCalcTests', 'testYeastPacketStock'                 ], suite : 'recipe')
test('Test mash water volumes'               , testRunner, args : ['RecipeCalcTests', 'testMashWaterVolumes'                 ], suite : 'recipe')
test('Test brew log volumes'                 , testRunner, args : ['RecipeCalcTests', 'testBrewLogVolumes'                   ], suite : 'recipe')
test('Test brew log top-up water'            , testRunner, args : ['RecipeCalcTests', 'testBrewLogTopUpWater'                ], suite : 'recipe')
test('Test grain to kettle efficiency'       , testRunner, args : ['RecipeCalcTests', 'testGrainToKettleEfficiency'          ], suite : 'recipe')
test('Test brewhouse efficiency to plan'     , testRunner, args : ['RecipeCalcTests', 'testBrewhouseEfficiencyToPlan'        ], suite : 'recipe')
test('Test scale recipe'                     , testRunner, args : ['RecipeCalcTests', 'testScaleRecipe'                      ], suite : 'recipe', timeout : 60)
test('Test printing brew log'                , testRunner, args : ['RecipeCalcTests', 'testPrintingBrewLog'                  ], suite : 'recipe')
test('Test brew log ABV'                     , testRunner, args : ['RecipeCalcTests', 'testBrewLogAbv'                       ], suite : 'recipe')
test('Test kettle hop absorption'            , testRunner, args : ['RecipeCalcTests', 'testKettleHopAbsorption'              ], suite : 'recipe')
test('Test pre-boil follows batch size'      , testRunner, args : ['RecipeCalcTests', 'testPreBoilFollowsBatchSize'          ], suite : 'recipe')
test('Test packaged volume'                  , testRunner, args : ['RecipeCalcTests', 'testPackagedVolume'                   ], suite : 'recipe')
test('Test batch size shortfall'             , testRunner, args : ['RecipeCalcTests', 'testBatchSizeShortfall'               ], suite : 'recipe')
test('Test HLT loss in water to heat'        , testRunner, args : ['RecipeCalcTests', 'testHltLossInWaterToHeat'             ], suite : 'recipe')
test('Test evaporation rate'                 , testRunner, args : ['RecipeCalcTests', 'testEvaporationRate'                  ], suite : 'recipe')
test('Test equipment default volumes'        , testRunner, args : ['RecipeCalcTests', 'testEquipmentDefaultVolumes'          ], suite : 'recipe')
test('Test mash tun heat capacity'           , testRunner, args : ['RecipeCalcTests', 'testMashTunHeatCapacity'              ], suite : 'recipe')
test('Test water alkalinity'                 , testRunner, args : ['RecipeCalcTests', 'testWaterAlkalinity'                  ], suite : 'recipe')
test('Test late fermentable additions'       , testRunner, args : ['RecipeCalcTests', 'testLateFermentableAdditions'         ], suite : 'recipe')
test('Test time-weighted boil gravity'       , testRunner, args : ['RecipeCalcTests', 'testTimeWeightedBoilGravity'          ], suite : 'recipe')
test('Test addition steps follow changes'    , testRunner, args : ['RecipeCalcTests', 'testAdditionStepsFollowStepChanges'   ], suite : 'recipe')
test('Test mash final rest temp'             , testRunner, args : ['RecipeCalcTests', 'testMashFinalRestTemp'                ], suite : 'recipe')
test('Test recipe snapshots'                 , testRunner, args : ['RecipeCalcTests', 'testRecipeSnapshot'                   ], suite : 'recipe')
test('Test kettle gravity averaging interval', testRunner, args : ['RecipeCalcTests', 'testKettleGravityAveragingInterval'   ], suite : 'recipe')
test('Test cannot remove only yield'         , testRunner, args : ['RecipeCalcTests', 'testCannotRemoveOnlyYield'            ], suite : 'recipe')
test('Test potential yield'                  , testRunner, args : ['RecipeCalcTests', 'testPotentialYield'                   ], suite : 'recipe')
test('Test top-up water'                     , testRunner, args : ['RecipeCalcTests', 'testTopUpWater'                       ], suite : 'recipe')
test('Test top-up water gravities'           , testRunner, args : ['RecipeCalcTests', 'testTopUpWaterGravities'              ], suite : 'recipe')
test('Test top-up water IBUs'                , testRunner, args : ['RecipeCalcTests', 'testTopUpWaterIbus'                   ], suite : 'recipe')
test('Test yeast addition stage'             , testRunner, args : ['RecipeCalcTests', 'testYeastAdditionStage'               ], suite : 'recipe')
test('Test priming sugar'                    , testRunner, args : ['RecipeCalcTests', 'testPrimingSugar'                     ], suite : 'recipe')
test('Test grain in mash'                    , testRunner, args : ['RecipeCalcTests', 'testGrainInMash'                      ], suite : 'recipe')
test('Test ingredient totals'                , testRunner, args : ['RecipeCalcTests', 'testIngredientTotals'                 ], suite : 'recipe')
test('Test decimal taste rating'             , testRunner, args : ['RecipeExtrasWidgetTests', 'testDecimalTasteRating'       ], suite : 'recipe')
test('Test mash infusion tool'               , testRunner, args : ['ToolTests', 'testMashInfusion'                           ], suite : 'recipe')
test('Test alcohol tool at zero Celsius'     , testRunner, args : ['ToolTests', 'testAlcoholToolZeroCelsius'                 ], suite : 'recipe')
test('Test OG correction calculations'       , testRunner, args : ['ToolTests', 'testOgCorrection'                           ], suite : 'recipe')
test('Test OG correction for recipes'        , testRunner, args : ['RecipeCalcTests', 'testOgCorrectionForRecipe'            ], suite : 'recipe')
# A couple of the serialization and BeerXML tests process everything in the default content, so might take a while on a slow machine
test('Test dotBeer imported recipe calcs'       , testRunner, args : ['SerializationTests', 'testDotBeerImportedRecipeCalcs'      ], suite : 'serialization')
test('Test dotBeer addition step correction'    , testRunner, args : ['SerializationTests', 'testDotBeerAdditionStepCorrection'   ], suite : 'serialization')
test('Test brew log calcs'                      , testRunner, args : ['SerializationTests', 'testBrewLogCalcs'                    ], suite : 'serialization')
test('Test dotBeer version handling'            , testRunner, args : ['SerializationTests', 'testDotBeerVersionHandling'          ], suite : 'serialization')
test('Test dotBeer export'                      , testRunner, args : ['SerializationTests', 'testDotBeerExport'                   ], suite : 'serialization')
test('Test dotBeer locked'                      , testRunner, args : ['SerializationTests', 'testDotBeerLocked'                   ], suite : 'serialization')
test('Test dotBeer target mash pH'              , testRunner, args : ['SerializationTests', 'testDotBeerTargetMashPh'             ], suite : 'serialization')
test('Test clear unused optional vessels'       , testRunner, args : ['SerializationTests', 'testClearUnusedOptionalVessels'      ], suite : 'serialization')
test('Test BeerXML null yield'                  , testRunner, args : ['SerializationTests', 'testBeerXmlNullYield'                ], suite : 'serialization')
test('Test NullSentinel'                        , testRunner, args : ['SerializationTests', 'testNullSentinel'                    ], suite : 'serialization')
test('Test BeerJSON round trip'                 , testRunner, args : ['SerializationTests', 'testBeerJsonRoundTrip'               ], suite : 'serialization')
test('Test BeerJSON integer times'              , testRunner, args : ['SerializationTests', 'testBeerJsonIntegerTimes'            ], suite : 'serialization')
test('Test JSON integer range'                  , testRunner, args : ['SerializationTests', 'testJsonIntegerRange'                ], suite : 'serialization')
test('Test BeerJSON hop addition timing'        , testRunner, args : ['SerializationTests', 'testBeerJsonHopAdditionTiming'       ], suite : 'serialization')
test('Test omit empty optional fields'          , testRunner, args : ['SerializationTests', 'testOmitEmptyOptionalFields'         ], suite : 'serialization')
test('Test yeast packet size'                   , testRunner, args : ['SerializationTests', 'testYeastPacketSize'                 ], suite : 'serialization')
test('Test dotBeer stock purchases'             , testRunner, args : ['SerializationTests', 'testDotBeerStockPurchases'           ], suite : 'serialization')
test('Test fermentable yield required on import', testRunner, args : ['SerializationTests', 'testFermentableYieldRequiredOnImport'], suite : 'serialization')
test('Test failed import leaves nothing behind' , testRunner, args : ['SerializationTests', 'testFailedImport'                    ], suite : 'serialization')
test('Test default content encoding'            , testRunner, args : ['SerializationTests', 'testDefaultContentEncoding'          ], suite : 'serialization')
test('Test yeast types'                         , testRunner, args : ['SerializationTests', 'testYeastTypes'                      ], suite : 'serialization')
test('Test BeerXML encodings'                   , testRunner, args : ['SerializationTests', 'testBeerXmlEncodings'                ], suite : 'serialization')
test('Test BeerXML export non-ASCII'            , testRunner, args : ['SerializationTests', 'testBeerXmlExportNonAscii'           ], suite : 'serialization')
test('Test all-in-one equipment import'         , testRunner, args : ['SerializationTests', 'testAllInOneEquipmentImport'         ], suite : 'serialization')
test('Test absorption rates import'             , testRunner, args : ['SerializationTests', 'testAbsorptionRatesImport'           ], suite : 'serialization')
test('Test units import'                        , testRunner, args : ['SerializationTests', 'testUnitsImport'                     ], suite : 'serialization')
test('Test BeerXML foundation volume'           , testRunner, args : ['SerializationTests', 'testBeerXmlFoundationVolume'         ], suite : 'serialization')
test('Test BeerXML mash tun figures'            , testRunner, args : ['SerializationTests', 'testBeerXmlMashTunFigures'           ], suite : 'serialization')
test('Test BeerXML top-up water'                , testRunner, args : ['SerializationTests', 'testBeerXmlTopUpWater'               ], suite : 'serialization')
test('Test BeerXML sparge fields'               , testRunner, args : ['SerializationTests', 'testBeerXmlSpargeFields'             ], suite : 'serialization')
test('Test folder paths'                        , testRunner, args : ['SerializationTests', 'testFolderPaths'                     ], suite : 'serialization')
test('Test equipment comparison'                , testRunner, args : ['SerializationTests', 'testEquipmentComparison'             ], suite : 'serialization')
test('Test boil and fermentation duplicates'    , testRunner, args : ['SerializationTests', 'testStepDuplicates'                  ], suite : 'serialization')
test('Test JSON number precision'               , testRunner, args : ['SerializationTests', 'testJsonNumberPrecision'             ], suite : 'serialization')
test('Test export of things without steps'      , testRunner, args : ['SerializationTests', 'testExportWithoutSteps'              ], suite : 'serialization')
test('Test re-import of everything'             , testRunner, args : ['SerializationTests', 'testReimport'                        ], suite : 'serialization', timeout : 120)
test('Test import large BeerXML file'           , testRunner, args : ['LargeFileImportTests', 'testBeerXml'                       ], suite : 'serialization', timeout :  60)
test('Test import BeerJSON styles'              , testRunner, args : ['LargeFileImportTests', 'testBeerJsonStyles'                ], suite : 'serialization', timeout :  60)
test('Test import BeerJSON hops and yeasts'     , testRunner, args : ['LargeFileImportTests', 'testBeerJsonHopsAndYeasts'         ], suite : 'serialization', timeout :  60)
test('Test import BeerJSON yeasts'              , testRunner, args : ['LargeFileImportTests', 'testBeerJsonYeasts'                ], suite : 'serialization', timeout :  60)
test('Test equipment volumes'                   , testRunner, args : ['SerializationTests', 'testEquipmentVolumes'                ], suite : 'serialization')
test('Test clear unused mash tun'               , testRunner, args : ['SerializationTests', 'testClearUnusedMashTun'              ], suite : 'serialization')
test('Test BeerXML export strictly valid'       , testRunner, args : ['BeerXmlTests', 'testExportIsStrictlyValid'                 ], suite : 'serialization', timeout : 60)
test('Test BeerXML schemas consistent'          , testRunner, args : ['BeerXmlTests', 'testSchemasConsistent'                     ], suite : 'serialization')
test('Test BeerXML repairs'                     , testRunner, args : ['BeerXmlTests', 'testRepairs'                               ], suite : 'serialization')
test('Test BeerXML no repairs to own files'     , testRunner, args : ['BeerXmlTests', 'testNoRepairsToOwnFiles'                   ], suite : 'serialization', timeout : 60)
test('Test BeerXML amounts'                     , testRunner, args : ['BeerXmlTests', 'testAmounts'                               ], suite : 'serialization')
test('Test BeerXML round trip details'          , testRunner, args : ['BeerXmlTests', 'testRoundTripDetails'                      ], suite : 'serialization')
test('Test BeerXML supplier'                    , testRunner, args : ['BeerXmlTests', 'testSupplier'                              ], suite : 'serialization')
test('Test BeerXML preprocessor'                , testRunner, args : ['BeerXmlTests', 'testPreprocessor'                          ], suite : 'serialization')
test('Test BeerXML unreadable files'            , testRunner, args : ['BeerXmlTests', 'testUnreadableFiles'                       ], suite : 'serialization')
test('Test BeerXML missing fields'              , testRunner, args : ['BeerXmlTests', 'testMissingFields'                         ], suite : 'serialization')
test('Test BeerXML from other programs'         , testRunner, args : ['BeerXmlTests', 'testImportFromOtherPrograms'               ], suite : 'serialization')

#===

doxygen = find_program('doxygen', required : false)
if not doxygen.found()
   warning('Doxygen not found - continuing without Doxygen support')
else
##   src_doxygen = files(
##      # source files
##      join_paths(meson.source_root(), 'src'),
##   )
   doxyfile = configure_file(input : 'docs/Doxyfile.meson.in',
                             output : 'Doxyfile',
                             configuration : exportedVariables,
                             install : false)
   custom_target('docs',
                 command: [doxygen, doxyfile],
                 input: doxyfile,
                 output: 'html',
                 install: false)
endif