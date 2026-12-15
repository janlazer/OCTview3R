//Qt includes
#include <QApplication>
#include <QCoreApplication>
#include "OCTview3R.h"
#include "applicationVersion.h"

int main(int argc, char** argv )
{
  QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
  QApplication app(argc, argv);
  QCoreApplication::setOrganizationName(QStringLiteral("UKE"));
  QCoreApplication::setApplicationName(QStringLiteral("OCTview3R"));
  QCoreApplication::setApplicationVersion(QStringLiteral(OCTVIEW_VERSION_TEXT));
  OCTview3R appOCTview3R;
  appOCTview3R.show();
  return app.exec();
}
