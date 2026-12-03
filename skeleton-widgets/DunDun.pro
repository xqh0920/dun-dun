QT += core gui widgets network

CONFIG += c++17
CONFIG -= app_bundle

TEMPLATE = app
TARGET = DunDun

INCLUDEPATH += ../third_party/sqlite
RC_FILE += app.rc

LIBS += -ladvapi32

HEADERS += scandialog.h searchdialog.h spacedialog.h quicksearch.h settingsdialog.h quarantinedialog.h indexstatusdialog.h welcomedialog.h version.h aikeystore.h aidialog.h visioncapture.h visiondialog.h ocrresultdialog.h
SOURCES += main.cpp scandialog.cpp searchdialog.cpp spacedialog.cpp quicksearch.cpp settingsdialog.cpp quarantinedialog.cpp indexstatusdialog.cpp welcomedialog.cpp aikeystore.cpp aidialog.cpp visioncapture.cpp visiondialog.cpp ocrresultdialog.cpp ../third_party/sqlite/sqlite3.c

QMAKE_CFLAGS += -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DEFAULT_MEMSTATUS=0
