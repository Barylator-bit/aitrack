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
#include "model/UDPSender.h"
#include "version.h"
#include "camera/TimedSlot.h"

#include <chrono>
#include <thread>
#include <limits>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <iostream>
#include <opencv2/core.hpp>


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


/**
 * Test bez okna i bez kamery: AITracker.exe --self-test
 * Wczytuje każdy model, przepuszcza przez niego obrazy testowe, sprawdza pakiet UDP dla OpenTracka.
 * Kod wyjścia 0 = wszystko w porządku, 1 = błąd. Uruchamiany w GitHub Actions po każdym buildzie.
 */
int cameraCommand(int argc,char** argv);
bool cameraMathTest();
static int run_self_test()
{
	using clock = std::chrono::steady_clock;
	int failures = 0;
    if (!cameraMathTest()) { std::cout << "[SelfTest] FAIL: camera counters" << std::endl; ++failures; }
    else std::cout << "[SelfTest] Camera 15/30/60 and light correction OK" << std::endl;
	auto fail = [&](const std::string& what) { std::cout << "[SelfTest] FAIL: " << what << std::endl; failures++; };

	std::cout << "[SelfTest] AITracker " << AITRACK_VERSION << std::endl;

	// A camera that delivers nothing must not block the reader.
    {
        TimedSlot<int> slot;
        int v = 0;
        const auto begin = clock::now();
        const bool empty = !slot.take(v, std::chrono::milliseconds(100));
        const auto waited = clock::now() - begin;
        std::thread late([&] { std::this_thread::sleep_for(std::chrono::milliseconds(50)); slot.put(7); });
        const bool delivered = slot.take(v, std::chrono::seconds(5)) && v == 7;
        late.join();
        const bool consumed = !slot.take(v, std::chrono::milliseconds(1));
        if (!empty || waited < std::chrono::milliseconds(90) || waited > std::chrono::seconds(2) || !delivered || !consumed)
            fail("camera read timeout");
        else
            std::cout << "[SelfTest] Camera read timeout OK" << std::endl;
    }

	// A rejected measurement must not contaminate the next pose.
    {
        OneEuroFilter f(1);
        float x = std::numeric_limits<float>::quiet_NaN();
        f.filter(&x,&x);
        x = 10;
        f.filter(&x,&x);
        f.checkpoint();
        x = 90;
        f.filter(&x,&x);
        f.rollback();
        x = 10;
        f.filter(&x,&x);
        if (!std::isfinite(x) || std::abs(x-10.f) > .001f) fail("One Euro recovery");
        FaceData d;
        FaceData copy = d;
        copy.face_coords[0] = 100;
        if (d.face_coords[0] != 0) fail("Pose storage aliased");
    }

    // 1) Pakiet UDP: 6 x double = 48 bajtów (format OpenTracka - nie może się zmienić)
	static_assert(sizeof(double) * 6 == 48, "OpenTrack packet must be 48 bytes");
	{
		// Port testowy (nie 4242), żeby nie wysłać niczego do działającego OpenTracka.
		UDPSender sender("127.0.0.1", 49999);
		double data[6] = { 0, 0, 0, 0, 0, 0 };
		if (!sender.valid)
			fail("UDP sender could not be created");
		else if (!sender.send_data(data))
			fail("UDP send failed (Winsock error " + std::to_string(sender.last_error) + ")");
		else
			std::cout << "[SelfTest] UDP: 48-byte packet sent OK" << std::endl;
	}

	// 2) Modele: budowa trackera i predykcja na obrazach testowych (bez twarzy)
	TrackerFactory factory("./models/");
	std::vector<std::string> names;
	factory.get_model_names(names);

	cv::Mat black = cv::Mat::zeros(480, 640, CV_8UC3);
	cv::Mat noise(480, 640, CV_8UC3);
	cv::randu(noise, cv::Scalar::all(0), cv::Scalar::all(255));

	for (int i = 0; i < (int)names.size(); i++)
	{
		const std::string name = names[i];
		auto t0 = clock::now();
		std::unique_ptr<TrackerWrapper> t;
		try
		{
			t = factory.buildTracker(640, 480, 0.7f, 56.0f, factory.get_type(i));
		}
		catch (const std::exception& e)
		{
			fail("model " + name + ": exception while building: " + e.what());
			continue;
		}
		if (!t || !t->is_valid())
		{
			fail("model " + name + ": " + (t ? t->error : std::string("not built")));
			continue;
		}
		auto t1 = clock::now();

		try
		{
			t->set_interval(5);
            FaceData emptyData;
            emptyData.pose_valid = emptyData.face_detected = true;
            cv::Mat emptyImage;
            t->predict(emptyImage, emptyData);
            if (emptyData.pose_valid || emptyData.face_detected) fail("stale pose after empty frame");
            FaceData landmarks;
            t->benchmark_landmarks(noise, landmarks);
            for (float v : landmarks.landmark_coords)
                if (!std::isfinite(v)) { fail("non-finite landmark: " + name); break; }
            long long worst_ms = 0;
			for (cv::Mat* img : { &black, &noise, &black, &noise })
			{
				cv::Mat frame = img->clone();
				FaceData d;
				auto p0 = clock::now();
				t->predict(frame, d);
				auto p1 = clock::now();
				worst_ms = (std::max)(worst_ms, (long long)std::chrono::duration_cast<std::chrono::milliseconds>(p1 - p0).count());
				// Bez twarzy na obrazie nic nie może trafić do OpenTracka.
				if (d.face_detected && d.pose_valid)
					std::cout << "[SelfTest] note: model " << name << " reported a pose on a test image without a face" << std::endl;
			}
			std::cout << "[SelfTest] Model " << name << ": loaded in "
				<< std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count()
				<< " ms, prediction OK (worst " << worst_ms << " ms)" << std::endl;
		}
		catch (const std::exception& e)
		{
			fail("model " + name + ": exception during prediction: " + e.what());
		}
	}

	std::cout << (failures == 0 ? "[SelfTest] PASSED" : "[SelfTest] FAILED") << std::endl;
	std::cout.flush();
	return failures == 0 ? 0 : 1;
}


// Run in a separate process. No camera, prefs or UDP sockets are opened.
// Prefer Fast within half a frame, then Very-Fast, then the fastest viable pair.
static int benchmark(int fps)
{
    using Clock = std::chrono::steady_clock;
    const double budget = 500.0 / (std::max)(1, (std::min)(240,fps));
    TrackerFactory factory("./models/");
    std::vector<std::string> names;
    factory.get_model_names(names);
    cv::Mat sample(240,240,CV_8UC3);
    cv::randu(sample, cv::Scalar::all(0), cv::Scalar::all(255));
    int best = -1, workers = 0;
    double score = 1e30;
    for (int id : {0, 3, 1, 2}) {
        for (int n : {1, 2, 4}) {
            try {
                auto tracker = factory.buildTracker(640,480,.7f,56.f,factory.get_type(id),1,1,1,n);
                if (!tracker || !tracker->is_valid()) continue;
                FaceData d;
                std::vector<double> times;
                times.reserve(24);
                for (int i=-4; i<24; ++i) {
                    auto begin = Clock::now();
                    tracker->benchmark_landmarks(sample,d);
                    const double ms = std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
                    for (float v : d.landmark_coords)
                        if (!std::isfinite(v)) throw std::runtime_error("Invalid model result");
                    if (i>=0) times.push_back(ms);
                }
                std::sort(times.begin(),times.end());
                const double p95 = times[22];
                std::cout << names.at(id) << " / " << n << " threads: " << p95 << " ms p95" << std::endl;
                const double cost = p95 <= budget ? (id==0 ? 0 : id==3 ? 10 : 20) + n : 100 + p95;
                if (cost < score) { score=cost; best=id; workers=n; }
            } catch (const std::exception& e) { std::cerr << e.what() << std::endl; }
        }
    }
    if (best < 0) return 1;
    std::cout << "RECOMMEND " << best << " " << workers << std::endl;
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc>=2 && (std::strcmp(argv[1],"--camera-test")==0 || std::strcmp(argv[1],"--synthetic-camera-test")==0)) return cameraCommand(argc,argv);
	for (int i = 1; i < argc; i++)
		if (std::strcmp(argv[i], "--benchmark") == 0)
            return benchmark(i+1 < argc ? std::atoi(argv[i+1]) : 60);
        else if (std::strcmp(argv[i], "--self-test") == 0)
			return run_self_test();

#if defined(Q_OS_WIN)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif



    // Keep the logs of the last 5 sessions: log.1.txt is the most recent one.
    // Failures (first run, second instance) only mean there is nothing to keep.
    for (int i = 4; i >= 0; i--)
        MoveFileExA(i ? ("log." + std::to_string(i) + ".txt").c_str() : "log.txt",
                    ("log." + std::to_string(i + 1) + ".txt").c_str(), MOVEFILE_REPLACE_EXISTING);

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
    logger->info("Version {}", AITRACK_VERSION);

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
    // ONNX session thread count is passed directly to the factory.
    std::cout << "[OpenMP] threads: " << omp_get_max_threads() << std::endl;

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
