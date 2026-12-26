/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * Application.cpp is part of Brewtarget, and is copyright the following authors 2009-2026:
 *   • A.J. Drobnich <aj.drobnich@gmail.com>
 *   • Brian Rower <brian.rower@gmail.com>
 *   • Chris Pavetto <chrispavetto@gmail.com>
 *   • Dan Cavanagh <dan@dancavanagh.com>
 *   • Daniel Moreno <danielm5@users.noreply.github.com>
 *   • Daniel Pettersson <pettson81@gmail.com>
 *   • Greg Meess <Daedalus12@gmail.com>
 *   • Mark de Wever <koraq@xs4all.nl>
 *   • Mattias Måhl <mattias@kejsarsten.com>
 *   • Matt Young <mfsy@yahoo.com>
 *   • Maxime Lavigne <duguigne@gmail.com>
 *   • Medic Momcilo <medicmomcilo@gmail.com>
 *   • Mik Firestone <mikfire@gmail.com>
 *   • Mikhail Gorbunov <mikhail@sirena2000.ru>
 *   • Philip Greggory Lee <rocketman768@gmail.com>
 *   • Rob Taylor <robtaylor@floopily.org>
 *   • Scott Peshak <scott@peshak.net>
 *   • Ted Wright <tedwright@users.sourceforge.net>
 *   • Théophane Martin <theophane.m@gmail.com>
 *
 * Brewtarget is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * Brewtarget is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <http://www.gnu.org/licenses/>.
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#include "Application.h"

#include <iostream>
#include <mutex> // For std::call_once etc

#include <QDebug>
#include <QDesktopServices>
#include <QDirIterator>
#include <QMessageBox>
#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include "BtSplashScreen.h"
#include "LatestReleaseFinder.h"
#include "Localization.h"
#include "MainWindow.h"
#include "PersistentSettings.h"
#include "ScreenshotTaker.h"
#include "calculations/Algorithms.h"
#include "calculations/ColorMethods.h"
#include "calculations/IbuMethods.h"
#include "calculations/RefractometerMethods.h"
#include "config.h"
#include "database/Database.h"
#include "measurement/Measurement.h"
#include "measurement/PhysicalQuantity.h"
#include "measurement/UnitSystem.h"
#include "model/BrewLog.h"
#include "model/Equipment.h"
#include "model/Fermentable.h"
#include "model/Hop.h"
#include "model/Instruction.h"
#include "model/Mash.h"
#include "model/Misc.h"
#include "model/Style.h"
#include "model/Water.h"
#include "model/Yeast.h"
#include "widgets/SmartAmounts.h"

// Needed for kill(2)
#if defined(Q_OS_UNIX)
#include <sys/types.h>
#include <signal.h>
#endif

namespace {

   bool interactive = true;

   //! \brief See \c Application::setScreenshotDir
   QString screenshotDirectory;

   //! \brief If this option is false, do not bother the user about new versions.
   bool tellUserAboutNewRelease = true;

   //! \brief Worker thread for finding the latest released version of the program
   QThread latestReleaseFinderThread;

   //! \brief Create a directory if it doesn't exist, popping a error dialog if creation fails
   bool createDir(QDir dir) {
      if( ! dir.mkpath(dir.absolutePath()) ) {
         // Write a message to the log, the usablity check below will alert the user
         QString errText(QObject::tr("Error attempting to create directory \"%1\""));
         qCritical() << errText.arg(dir.path());
      }

      // It's possible that the path exists, but is useless to us
      if( ! dir.exists() || ! dir.isReadable() ) {

         QString errText{QObject::tr("\"%1\" cannot be read.")};
         qWarning() << errText.arg(dir.path());
         if (Application::isInteractive()) {
            QString errTitle(QObject::tr("Directory Problem"));
            QMessageBox::information(
               nullptr,
               errTitle,
               errText.arg(dir.path())
            );
         }
         return false;
      }

      return true;
   }

   //! \brief Ensure our directories exist.
   bool ensureDirectoriesExist() {
      //
      // A missing resource directory is a serious issue, without it, we're missing the default DB, sound files &
      // translations.  We could attempt to create it, like the other config/data directories, but an empty resource
      // dir is just as bad as a missing one.  So, instead, we'll display a little more dire warning.
      //
      // .:TBD:. Maybe we should terminate the app here as it's likely that there's some problem with the install and
      //         users are going to hit other problems, including the program crashing.
      //
      QDir const resourceDir = Application::getResourceDir();
      bool const resourceDirSuccess = resourceDir.exists();
      if (!resourceDirSuccess) {
         QString const errMsg{
            QObject::tr("Resource directory %1 is missing.  Without this directory and its contents, the software "
                        "will not operate correctly and may terminate abruptly.").arg(resourceDir.absolutePath())
         };
         qCritical() << Q_FUNC_INFO << errMsg;

         if (Application::isInteractive()) {
            QMessageBox::critical(
               nullptr,
               QObject::tr("Directory Problem"),
               errMsg
            );
         }
      } else {
         qInfo() << Q_FUNC_INFO << "Resource directory" << resourceDir.absolutePath() << "exists";
         QString directoryListing;
         QTextStream dirListStream{&directoryListing};
         QDirIterator ii(resourceDir.absolutePath(), QDirIterator::Subdirectories);
         while (ii.hasNext()) {
            // For the moment, the output format is a bit clunky, and we do not correctly skip over things we should
            // omit such as the parent directory from the ".." link, or multiple visits to the current directory by the
            // iterator.
            if (auto fileName = ii.next(); fileName != "..") {
               auto fileInfo = ii.fileInfo();
               dirListStream <<
                  "   " << fileInfo.absoluteFilePath() << "\t\t(" << fileInfo.permissions() << ") " << fileInfo.size() <<
                  " bytes\n";
            }

         }
         qDebug().noquote() << Q_FUNC_INFO << "Resource directory contents:" << '\n' << directoryListing;
      }

      return resourceDirSuccess &&
             createDir(PersistentSettings::getConfigDir()) &&
             createDir(PersistentSettings::getUserDataDir());
   }

   /**
    * \brief The units in \c Measurement::UnitSystems::volumePerMass_UsCustomary used to be in the wrong order.  When we
    *        corrected this, qt/lb and ft^3/lb swapped places.  Since what we store in the config file is the position of
    *        the unit in the list (eg "scaleSmall"), we need to update this for any field where the user chose one of
    *        those two units.  Otherwise, eg, a mash thickness that the user wants to see in qt/lb would be in ft^3/lb.
    */
   void updateVolumePerMassScales() {
      using RelativeScale = Measurement::UnitSystem::RelativeScale;

      // NB: We get called before Measurement::loadMeasurementDisplayPreferences, so we have to look directly at the
      //     setting for which units to use when the user didn't choose anything for a specific field.
      bool const usCustomaryByDefault =
         Measurement::UnitSystems::volumePerMass_UsCustomary.uniqueName ==
         PersistentSettings::value_ck(
            Measurement::getSettingsNameUnitSystem(Measurement::PhysicalQuantity::VolumePerMass)
         ).toString();

      // These are all the places we show a Measurement::PhysicalQuantity::VolumePerMass
      struct Field {
         char const * owningWindowName;
         char const * fieldName;
      };
      for (auto const & field : {Field{"EquipmentEditor"   , "lineEdit_grainAbsorption"    },
                                 Field{"EquipmentEditor"   , "lineEdit_hopAbsorptionLeaf"  },
                                 Field{"EquipmentEditor"   , "lineEdit_hopAbsorptionPellet"},
                                 Field{"MashEditor"        , "lineEdit_thickness"          },
                                 Field{"MashStepEditor"    , "lineEdit_thickness"          },
                                 Field{"MashStepTableModel", "WaterToGrain"                }}) {
         auto const systemOfMeasurement = SmartAmounts::getForcedSystemOfMeasurement(field.owningWindowName,
                                                                                    field.fieldName);
         bool const isUsCustomary =
            systemOfMeasurement ? *systemOfMeasurement == Measurement::SystemOfMeasurement::UsCustomary :
                                  usCustomaryByDefault;
         if (!isUsCustomary) {
            continue;
         }

         auto const oldScale = SmartAmounts::getForcedRelativeScale(field.owningWindowName, field.fieldName);
         if (oldScale == RelativeScale::Large) {
            SmartAmounts::setForcedRelativeScale(field.owningWindowName, field.fieldName, RelativeScale::Small);
         } else if (oldScale == RelativeScale::Small) {
            SmartAmounts::setForcedRelativeScale(field.owningWindowName, field.fieldName, RelativeScale::Large);
         }
      }
      return;
   }

   //! \brief Every so often, we need to update the config file itself. This does that.
   void updateConfig() {
      int configVersion = PersistentSettings::value_ck(PersistentSettings::Names::config_version, QVariant(0)).toInt();
      while ( configVersion < PersistentSettings::latestConfigVersion ) {
         switch ( ++configVersion ) {
            case 1:
               {
                  // Update the dbtype, because I had to increase the NODB value from -1 to 0
                  Database::DbType newType =
                     static_cast<Database::DbType>(
                        PersistentSettings::value_ck(PersistentSettings::Names::dbType,
                                                     static_cast<int>(Database::DbType::None)).toInt() + 1
                     );
                  // Write that back to the config file
                  PersistentSettings::insert_ck(PersistentSettings::Names::dbType, static_cast<int>(newType));
               }
               break;
            case 2:
               updateVolumePerMassScales();
               break;
         }
         // Make sure we don't do it again
         PersistentSettings::insert_ck(PersistentSettings::Names::config_version, QVariant(configVersion));
      }
      return;
   }

   /**
    * \brief This is only called from \c Application::getResourceDir to initialise the variable it returns
    *
    * \param resourceDirVar The static local variable inside Application::getResourceDir that is normally not accessible
    *                       outside that function, and which needs to be initialised exactly once.
    */
   void initResourceDir(QDir & resourceDirVar) {
      //
      // Directory locations are complicated on Linux because different distros can do things differently.  (See comment
      // in main CMakeLists.txt for more info.)  Also, the documentation for QCoreApplication::applicationDirPath() says
      // "Warning: On Linux, this function will try to get the path from the /proc file system. If that fails, it
      // assumes that argv[0] contains the absolute file name of the executable. The function also assumes that the
      // current directory has not been changed by the application."
      //
      // So, on Linux, our choices are:
      //   (1) Assume that binary is in /usr/bin and resources are in /usr/share/[application name].  This should be
      //       right most of the time, because it's what most of the big distros do.  But it could be a problem, eg,
      //       someone compiling from source might want to use:
      //          - /usr/local/bin and /usr/local/share/[application name], or
      //          - $HOME/.local/bin and $HOME/.local/share/[application name]
      //       Moreover, in container packages, things can have very different paths, eg /app/bin is standard inside a
      //       Flatpak container.
      //   (2) Get the directory at run-time from Qt.  If Qt is able to read from the /proc pseudo file system then the
      //       info will be spot on as it comes from the kernel.  AFAICT the warning in the Qt doco is only because,
      //       technically, we can't guarantee that /proc will always be mounted in every instance of every Linux
      //       install.
      //   (3) Set the install directory at compile time and inject that value into the code.  This is fine if you're
      //       building and installing on the same machine, but might be problematic if we're building multiple target
      //       packages on one machine and they don't all have the same install directory.
      //
      // Historically we did (3) for Linux (and (2) for other platforms), but this occasionally led to problems when
      // people were doing their own compilation.   So, now, we do (2) for everything but use (3) as the back-up on
      // Linux in the (hopefully extremely rare) case that /proc is not available.
      //
      // ADDITIONALLY, we need to handle the case of the brewtarget_tests application we build to run unit tests.  This
      // lives in the mbuild (meson) or build (CMake) directory and needs to get its resources from the source tree
      // (../data directory).
      //
      QString path = QCoreApplication::applicationDirPath();
      if (!path.endsWith('/')) {
         path += "/";
      }

      // Note that the Qt "application name" is not the same as the executable name on disk; it is what is set by the
      // call to QCoreApplication::setApplicationName when the application is started.
      QString const applicationName = QCoreApplication::applicationName();
      qInfo() <<
         Q_FUNC_INFO << "Application name" << applicationName << "; QCoreApplication::applicationDirPath()" << path;
      if (applicationName.endsWith("-test")) {
         qInfo() << Q_FUNC_INFO << "Assuming this is Unit Testing executable and resources are in ../data directory";
         path += "../data/";
      } else {

#if defined(Q_OS_LINUX)
         // === Linux ===
         // We'll assume the return value from QCoreApplication::applicationDirPath is invalid if it does not end in
         // /bin (because there's no way it would make sense for us to be in an /sbin directory
         if (path.endsWith("/bin/")) {
            path += QString{"../share/%1/"}.arg(CONFIG_APPLICATION_NAME_LC);
         } else {
            qWarning() <<
               Q_FUNC_INFO << "Cannot determine application binary location (got" << path << ") so using compile-time "
               "constant for resource dir:" << CONFIG_DATA_DIR;
            path = QString(CONFIG_DATA_DIR);
         }
#elif defined(Q_OS_MACOS)
         // === Mac ===
         // We should be inside an app bundle.
         path += "../Resources/";
#elif defined(Q_OS_WIN)
         // === Windows ===
         path += "../data/";
#else
#error "Unsupported OS"
#endif
      }
      resourceDirVar = QDir{path};

      qInfo() << Q_FUNC_INFO << "Determined resource directory is" << resourceDirVar.absolutePath();
      return;
   }

}

QDir Application::getResourceDir() {
   //
   // We want to initialise the resourceDir exactly once.  Using std::call_once means that happens even in a
   // multithreaded application.
   //
   static std::once_flag initFlag_resourceDir;
   static QDir resourceDir;

   std::call_once(initFlag_resourceDir, initResourceDir, resourceDir);

   return resourceDir;
}

QString Application::userHomeDir() {
   if (QString const snapRealHome{qEnvironmentVariable("SNAP_REAL_HOME")};
       !snapRealHome.isEmpty() && QDir{snapRealHome}.exists()) {
      return snapRealHome;
   }
   return QDir::homePath();
}

bool Application::isStoreInstalledSnap() {
   //
   // When an application is running inside a Snap, the Snap runtime sets several environment variables (which are not
   // normally set for applications running outside a Snap).  They include:
   //    - SNAP – path to the mounted snap.
   //    - SNAP_NAME – name of the running snap.
   //    - SNAP_REVISION – installed revision number.
   //    - SNAP_VERSION – version declared in snapcraft.yaml.
   //
   if (!qEnvironmentVariableIsSet("SNAP")) {
      return false;
   }
   QString const snapRevision{qEnvironmentVariable("SNAP_REVISION")};
   return !snapRevision.isEmpty() && !snapRevision.startsWith('x');
}

bool Application::initialize() {
   // Need these for changed(QMetaProperty, QVariant) to be emitted across threads.
   qRegisterMetaType<QMetaProperty>();
   qRegisterMetaType<Equipment *>();
   qRegisterMetaType<Mash      *>();
   qRegisterMetaType<Style     *>();
   qRegisterMetaType<QList<BrewLog    *>>();
   qRegisterMetaType<QList<Hop         *>>();
   qRegisterMetaType<QList<Instruction *>>();
   qRegisterMetaType<QList<Fermentable *>>();
   qRegisterMetaType<QList<Misc        *>>();
   qRegisterMetaType<QList<Yeast       *>>();
   qRegisterMetaType<QList<Water       *>>();

   // Make sure all the necessary directories and files we need exist before starting.
   ensureDirectoriesExist();

   // TODO: Seems a bit ugly that we call readSystemOptions here but saveSystemOptions from MainWindow::closeEvent.
   // In the long run, it would be a lot more elegant to use RAII to automatically store everything we read from
   // PersistentSettings.
   //
   Application::readSystemOptions();

   // Load in the default / remembered translations
   Localization::loadTranslations();

   QLocale const & locale = Localization::getLocale();
   qInfo() <<
      "Locale:" << locale.name() << "(Decimal point:" << locale.decimalPoint() << "/ Thousands separator:" <<
      locale.groupSeparator() << ")";

#if defined(Q_OS_MACOS)
   qt_set_sequence_auto_mnemonic(true); // turns on Mac Keyboard shortcuts
#endif

   unsigned int numResources {0};
   QDirIterator resource(":", QDirIterator::Subdirectories);
   while (resource.hasNext()) {
      // QDirIterator::nextFileInfo() both advances the iterator and returns the result of QDirIterator::fileInfo() on
      // the advanced iterator.  Some might call this unnecessary interface bloat, but it's there so we might as well
      // use it.
      QFileInfo fileInfo = resource.nextFileInfo();
      // Uncomment the following to list all the entries in our resource bundle.  This can be helpful at certain points
      // in debugging, but is not normally needed.
//      qDebug() << "Resource:" << fileInfo.absoluteFilePath() << "- size:" << fileInfo.size() << "bytes";
      // It should be impossible that a resource compiled into the binary doesn't exist!
      Q_ASSERT(fileInfo.exists());
      ++numResources;
   }
   qInfo() << Q_FUNC_INFO << "Number of resources compiled into binary:" << numResources;

   // Check if the database was successfully loaded before
   // loading the main window.
   qInfo() << Q_FUNC_INFO << "Loading Database...";
   return Database::instance().loadSuccessful();
}

void Application::cleanup() {
   qDebug() << Q_FUNC_INFO << CONFIG_APPLICATION_NAME_UC << "is cleaning up.";
   // Should I do qApp->removeTranslator() first?
   MainWindow::DeleteMainWindow();

   qDebug() << Q_FUNC_INFO << "Unloading database";
   Database::instance().unload();

   qDebug() << Q_FUNC_INFO << "Done cleaning up";
   return;
}

bool Application::isInteractive() {
   return interactive;
}

void Application::setInteractive(bool val) {
   interactive = val;
   return;
}

void Application::setScreenshotDir(QString const & dir) {
   screenshotDirectory = dir;
   return;
}

QString const & Application::screenshotDir() {
   return screenshotDirectory;
}

bool Application::isScreenshotMode() {
   return !screenshotDirectory.isEmpty();
}

int Application::run() {
   int ret = 0;

   BtSplashScreen splashScreen;
   splashScreen.show();
   qApp->processEvents();
   if (!Application::initialize()) {
      Application::cleanup();
      return 1;
   }

   //
   // Make sure the MainWindow singleton exists, but don't initialise it just yet.  We're going to use the end of the
   // initialisation to trigger the background thread that checks to see whether a new version of the program is
   // available, so we want to set that background thread up first.  (But we need the MainWindow object to exist, so we
   // can connect signals and slots.)
   //
   MainWindow & mainWindow = MainWindow::instance();

   //
   // It feels a bit wrong these days to be calling `new` directly, but it is the way to do things in Qt.  We tell the
   // framework about the object we've created, and it handles clean-up for us.
   //
   LatestReleaseFinder * latestReleaseFinder = new LatestReleaseFinder{};
   latestReleaseFinder->moveToThread(&latestReleaseFinderThread);
   mainWindow.connect(&latestReleaseFinderThread, &QThread::finished, latestReleaseFinder, &QObject::deleteLater);

   //
   // NB: We have to be a bit careful about sending signals across threads.  AIUI, if we connected to a freestanding
   //     function, rather than a member function of a QObject subclass, the slot would get run on the caller's thread.
   //     We don't want that, so we connect to MainWindow::checkAgainstLatestRelease, which allows us to use a queued
   //     connection whereby the slot gets run in the program's main Qt event loop.  (If the slot were run on the
   //     caller's thread -- ie the thread created above for LatestReleaseFinder -- then various things inside Qt will
   //     break eg when we use QMessageBox or QDesktopServices::openUrl.)
   //
   //
   // If we were installed from the Snap Store, snapd keeps us up-to-date, so there is no point checking for new
   // releases (and it would be misleading to offer to take the user to the GitHub download page).
   //
   if (Application::isStoreInstalledSnap()) {
      qInfo() << Q_FUNC_INFO << "Running as Snap Store install, so not checking for new releases";
   } else if (Application::isScreenshotMode()) {
      qInfo() << Q_FUNC_INFO << "Generating screenshots, so not checking for new releases";
   } else {
      mainWindow.connect(&mainWindow, &MainWindow::initialisedAndVisible, latestReleaseFinder, &LatestReleaseFinder::checkMainRespository, Qt::QueuedConnection);
   }
   mainWindow.connect(latestReleaseFinder, &LatestReleaseFinder::foundLatestRelease, &mainWindow        , &MainWindow::checkAgainstLatestRelease    , Qt::QueuedConnection);
   latestReleaseFinderThread.start();

   mainWindow.initialiseAndMakeVisible();
   splashScreen.finish(&mainWindow);

   if (Application::isScreenshotMode()) {
      //
      // Take the screenshots once the event loop is running (so that the main window has been laid out), then quit.
      //
      QTimer::singleShot(0, &mainWindow, [&mainWindow]() {
         bool const succeeded = ScreenshotTaker::takeAll(mainWindow, Application::screenshotDir());
         qApp->exit(succeeded ? 0 : 1);
         return;
      });
   }

   // TODO: According to https://doc.qt.io/qt-6/qapplication.html#exec, there are circumstances where exec() does not
   //       return, so best practice is to connect clean-up code to the aboutToQuit() signal, instead of putting it in
   //       the application's main() function.
   do {
      ret = qApp->exec();
   } while (ret == 1000);

   //
   // Ensure the thread we spawned to check for new versions is properly terminated
   //
   qDebug() << Q_FUNC_INFO << "Stopping extra thread";
   latestReleaseFinderThread.quit();
   latestReleaseFinderThread.wait();

   Application::cleanup();

   qDebug() << Q_FUNC_INFO << "Cleaned up.  Returning " << ret;

   return ret;
}

void Application::readSystemOptions() {
   // update the config file before we do anything
   updateConfig();

   //================Version Checking========================
   tellUserAboutNewRelease = PersistentSettings::value_ck(PersistentSettings::Names::check_version, QVariant(true)).toBool();
   qDebug() << Q_FUNC_INFO << "tellUserAboutNewRelease=" << tellUserAboutNewRelease;

   Measurement::loadMeasurementDisplayPreferences();

     IbuMethods::loadFormula();
   ColorMethods::loadFormula();
   RefractometerMethods::loadSettings();

   //=======================Language & Date format===================
   Localization::loadSettings();

   return;

}

void Application::saveSystemOptions() {
   PersistentSettings::insert_ck(PersistentSettings::Names::check_version, tellUserAboutNewRelease);
   //setOption("user_data_dir", userDataDir);

   Localization::saveSettings();

     IbuMethods::saveFormula();
   ColorMethods::saveFormula();
   RefractometerMethods::saveSettings();

   Measurement::saveMeasurementDisplayPreferences();

   return;
}


/**
 * \brief This is called to tell us the version number of the latest release of the program in its main GitHub
 *        repository.
 *
 *        See comment in \c Application::run for why this gets called from \c MainWindow::checkAgainstLatestRelease.
 */
void Application::checkAgainstLatestRelease(QVersionNumber const latestRelease) {

   //
   // We used to just compare if the remote version is the same as the current one, but it then gets annoying if you
   // are running the nightly build and it keeps asking if you want to, eg, download 4.0.0 because you're "only"
   // running 4.0.1.  So now we do it properly, letting QVersionNumber do the heavy lifting for us.
   //
   QVersionNumber const currentlyRunning{QVersionNumber::fromString(CONFIG_VERSION_STRING)};

   qInfo() <<
      Q_FUNC_INFO << "Latest release is" << latestRelease.toString() << ") ; currently running" <<
      CONFIG_VERSION_STRING << "(parsed as" << currentlyRunning.toString() << ")";

   if (latestRelease > currentlyRunning) {
      //
      // Users can turn off the notification about new versions, though note below that this gets reset once they are
      // running the latest version again.
      //
      if (!tellUserAboutNewRelease) {
         qInfo() << Q_FUNC_INFO << "Check for new version is disabled";
         return;
      }

      //
      // The latest release is newer than what we are currently running.
      // See if the user wants to download the newer version.
      //
      bool const wantsToDownload {
         QMessageBox::Yes == QMessageBox::information(
            //
            // I think it's OK for this 'parent' parameter to be nullptr, rather than &MainWindow::instance(), because
            // this is a modal dialog that Qt creates and destroys for us (ie it doesn't need to be "owned" by
            // MainWindow for clean-up purposes).
            //
            nullptr,
            QObject::tr("New Version"),
            QObject::tr("Version %1 is now available. Download it?").arg(latestRelease.toString()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes
         )
      };
      if (wantsToDownload) {
         //
         // It would be a bit of a tall order for the program to upgrade itself in place.  We just take the user to
         // the release download page.
         //
         static QUrl const releasesPageUrl{QString{"%1/releases"}.arg(CONFIG_GITHUB_URL)};
         qDebug() << Q_FUNC_INFO << "Opening browser at" << releasesPageUrl;
         QDesktopServices::openUrl(releasesPageUrl);
      } else {
         //
         // If the user doesn't want to be taken to the download page, give them the option to stop being reminded
         // about the new release.
         //
         if(QMessageBox::question(nullptr,
                                  QObject::tr("New Version"),
                                  QObject::tr("Stop bothering you about new versions?"),
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::Yes) == QMessageBox::Yes) {
            // ... make a note to stop bothering the user about the new version.
            tellUserAboutNewRelease = false;
         }
      }
      return;
   }

   //
   // The user is already running the latest release.  Make sure the user gets notified when a newer release is
   // available.  (They can then turn off that notification if they want.)  Essentially, this means that, every time
   // the user installs whatever the latest version of the software is, we ensure that we will tell them at least
   // once when there is a new release.
   //
   tellUserAboutNewRelease = true;
   return;
}

void Application::abort() {
   // Ask the application nicely to quit
   QCoreApplication::quit();
   // If it didn't, we have to insist!
   QCoreApplication::exit(1);
   // If insisting doesn't work, there's one final option
   exit(1);
}