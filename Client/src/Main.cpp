#ifndef _DEBUG
#pragma comment(linker, "/SUBSYSTEM:windows /ENTRY:mainCRTStartup")
#endif // !_DEBUG


#include <QtWidgets/QApplication>
#include <QStyleFactory>
#include <QPalette>
#include <QColor>
#include "view/WindowMain.h"
#include "presenter/presenter.h"
#include "model/Config.h"
#include <omp.h>
#include "tracker/TrackerFactory.h"

#include "spdlog/spdlog.h"
#include "spdlog/sinks/basic_file_sink.h"

#include "view/DarkTitleBar.h"


/**
 * Ciemny motyw: wbudowany styl Qt "Fusion" + ciemna paleta + kilka reguł stylu.
 * Bez dodatkowych plików i bibliotek, więc nie zwiększa rozmiaru programu.
 */
static void apply_dark_theme(QApplication& app)
{
	app.setStyle(QStyleFactory::create("Fusion"));

	const QColor bg(32, 32, 32);          // tło okien
	const QColor base(24, 24, 24);        // pola edycji
	const QColor panel(45, 45, 48);       // przyciski
	const QColor text(224, 224, 224);
	const QColor disabled(110, 110, 110);
	const QColor accent(10, 132, 255);    // niebieski akcent

	QPalette p;
	p.setColor(QPalette::Window, bg);
	p.setColor(QPalette::WindowText, text);
	p.setColor(QPalette::Base, base);
	p.setColor(QPalette::AlternateBase, bg);
	p.setColor(QPalette::ToolTipBase, panel);
	p.setColor(QPalette::ToolTipText, text);
	p.setColor(QPalette::Text, text);
	p.setColor(QPalette::Button, panel);
	p.setColor(QPalette::ButtonText, text);
	p.setColor(QPalette::BrightText, Qt::white);
	p.setColor(QPalette::Link, accent);
	p.setColor(QPalette::Highlight, accent);
	p.setColor(QPalette::HighlightedText, Qt::white);
	p.setColor(QPalette::Disabled, QPalette::Text, disabled);
	p.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
	p.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
	app.setPalette(p);

	app.setStyleSheet(
		"QPushButton { background: #2d2d30; border: 1px solid #3f3f46; border-radius: 4px; padding: 4px 10px; }"
		"QPushButton:hover { background: #3a3a3f; border-color: #0a84ff; }"
		"QPushButton:pressed { background: #0a84ff; }"
		"QPushButton:disabled { color: #6e6e6e; border-color: #333333; }"
		"QLineEdit, QSpinBox, QComboBox { background: #181818; border: 1px solid #3f3f46; border-radius: 3px; }"
		"QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border-color: #0a84ff; }"
		"QToolTip { color: #e0e0e0; background: #2d2d30; border: 1px solid #3f3f46; }"
	);
}


int main(int argc, char *argv[])
{

#if defined(Q_OS_WIN)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif



    std::shared_ptr<spdlog::logger> logger;
    try
    {
        logger = spdlog::basic_logger_mt("aitrack", "log.txt", true);
        logger->flush_on(spdlog::level::info);
    }
    catch (const spdlog::spdlog_ex& ex)
    {
        std::cout << "Log init failed: " << ex.what() << std::endl;
    }


    logger->info(" ----------  AITRACK LOG   ----------");

    auto conf_mgr = std::make_unique<ConfigMgr>("./prefs.ini");
    logger->info("Created/Found prefs.ini");

    auto state = conf_mgr->getConfig();
    if (state.onnx_set_env_threads) {
        std::wstring ws = std::to_wstring(state.onnx_env_threads);
        SetEnvironmentVariable(LPWSTR(L"OMP_NUM_THREADS"), ws.c_str());
    }
    if (state.onnx_set_num_threads) {
        omp_set_num_threads(state.onnx_num_threads);
    }
    if (state.onnx_set_dynamic) {
        omp_set_dynamic(state.onnx_dynamic);
    }
    // Ta wersja ONNX Runtime liczy na OpenMP - liczbę wątków ustawia prefs.ini (onnx_num_threads).
    std::cout << "[ONNX] OpenMP threads: " << omp_get_max_threads() << std::endl;

    QApplication app(argc, argv);
    apply_dark_theme(app);

    WindowMain w;
    w.show();
    set_dark_title_bar(&w);

    auto t_factory = std::make_unique<TrackerFactory>("./models/");

    Presenter p((IView&)w, std::move(t_factory), std::move(conf_mgr));
    logger->info("App initialized");

    return app.exec();
}
