# Standalone qmake project: not included by calaos_installer.pro.
#   mkdir -p /tmp/installer_tests_build && cd /tmp/installer_tests_build
#   qmake6 <repo>/tests/tests.pro && make -j$(nproc) && make check
TEMPLATE = subdirs

SUBDIRS += tst_projectmanager tst_devices tst_widgetioproperties tst_analogbounds tst_iodoccatalogue tst_roomteardown tst_teardownorder tst_iomove tst_deleteimpact tst_hometree tst_climateprogram tst_servertypes tst_onlineconfig tst_onlinesession tst_onlinedialogs tst_backuparchive tst_devicecommand tst_devicetemplates tst_dialognewdevice tst_deviceedit tst_esphomediscovery tst_timezonehelper tst_builddirs tst_apptheme tst_remoteuiwidget tst_replacedroles tst_hadiscovery tst_conditionform tst_mqttclient tst_zigbee2mqtt tst_cameraview tst_esptoolrelease tst_httpclient tst_flashtoolmanager tst_toolupdateprompt tst_climateprogramdialog tst_climateprogramids tst_climateprogramselector tst_flashconsole
