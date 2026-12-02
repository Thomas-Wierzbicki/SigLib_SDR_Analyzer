#include "SigLib_SDR_Analyzer.h"
#include <QtWidgets/QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    SigLib_SDR_Analyzer window;
    window.show();
    return app.exec();
}
