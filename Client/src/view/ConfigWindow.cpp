#include "ConfigWindow.h"
#include <QDialog>
#include <QProcess>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QComboBox>
#include <string>

#include <QDesktopServices>
#include <QUrl>
#include <QPushButton>
#include <QMessageBox>
#include <QColorDialog>
#include <QColor>
#include <QLabel>

#include "DarkTitleBar.h"

ConfigWindow::ConfigWindow(IRootView *prev_window, QWidget *parent)
	: QWidget(parent), calibration_window((IRootView* )this)
{
	ui.setupUi(this);

	this->parentView = prev_window;

	// References to UI objects
	gp_box_camera_prefs = findChild<QGroupBox*>("gbCamera");
	gp_box_address = findChild<QGroupBox*>("sendGroupbox");
	gp_box_priors = findChild<QGroupBox*>("paramsGroupBox");
	gp_box_image_prefs = gp_box_camera_prefs->findChild<QGroupBox*>("gbImageParams");

	btn_apply = findChild<QPushButton*>("applyBtn");
	btn_calibrate = findChild<QPushButton*>("calibrateBtn");

	input_camera = gp_box_camera_prefs->findChild<QComboBox*>("cameraIdSelector");
	width_selector = gp_box_camera_prefs->findChild<QSpinBox*>("imgWidthSelector");
	height_selector = gp_box_camera_prefs->findChild<QSpinBox*>("imgHeightSelector");
	fps_selector = gp_box_camera_prefs->findChild<QSpinBox*>("fpsSelector");
	gain_slider = gp_box_image_prefs->findChild<QSlider*>("sliderGain");
	exposure_slider = gp_box_image_prefs->findChild<QSlider*>("sliderExposure");


	ip_field = gp_box_address->findChild<QLineEdit*>("ipField");
	port_field = gp_box_address->findChild<QLineEdit*>("portField");

	check_auto_update = findChild<QCheckBox*>("updateChckbox");
	check_stabilization_landmarks = gp_box_priors->findChild<QCheckBox*>("landmarkStabChck");
	check_enable_tracking_shortcut = findChild<QCheckBox*>("enableTrackingCheckbox");
	cb_modelType = gp_box_priors->findChild<QComboBox*>("modeltypeSelect");
	distance_param = gp_box_priors->findChild<QLineEdit*>("distanceField");
	fov_param = gp_box_priors->findChild<QLineEdit*>("fovField");

	// --- v1.0-alpha: zmiany interfejsu ---

	// 1) "Custom brightness" (gain/exposure) ukryte - ustawienia obrazu robimy
	//    w ustawieniach kamery Windows (przycisk poniżej), nie w AITracku.
	gp_box_image_prefs->setChecked(false);
	gp_box_image_prefs->hide();

	// 2) Przycisk otwierający ustawienia kamer w Windows (jasność, kontrast, reset itd.)
	QPushButton* btn_cam_settings = new QPushButton(QString("Camera settings (Windows)"), gp_box_camera_prefs);
	btn_cam_settings->setGeometry(15, 172, 200, 30);
	// (teksty w interfejsie bez polskich znaków, żeby kompilator nie zepsuł kodowania)
	btn_cam_settings->setToolTip(QString(
		"Opens Windows Settings > Cameras: brightness, contrast "
		"and camera reset (e.g. when the image is too dark)."));
	connect(btn_cam_settings, &QPushButton::released, this, []() {
		QDesktopServices::openUrl(QUrl("ms-settings:camera"));
	});

	// 2b) Kolory podglądu (w miejscu ukrytej sekcji jasności)
	QLabel* colors_title = new QLabel(QString("Preview colors"), gp_box_camera_prefs);
	colors_title->setGeometry(15, 215, 200, 20);
	btn_color_box = add_color_row(gp_box_camera_prefs, 240, "Face box", &color_box,
		"Color of the rectangle around the detected face.");
	btn_color_ok = add_color_row(gp_box_camera_prefs, 275, "Points (sent)", &color_points_ok,
		"Color of the face points when the pose is sent to OpenTrack.");
	btn_color_rejected = add_color_row(gp_box_camera_prefs, 310, "Points (rejected)", &color_points_rejected,
		"Color of the face points when the pose was rejected (not sent to OpenTrack).");

	// 3) Automatyczne sprawdzanie aktualizacji - na razie wyłączone i ukryte.
	check_auto_update->setChecked(false);
	check_auto_update->hide();

	// 4) Przywracanie ustawień fabrycznych - obok Apply (Apply zwężony).
	btn_apply->setGeometry(370, 375, 180, 34);
    performanceButton = new QPushButton("Performance...", this);
    performanceButton->setGeometry(190,375,170,34);
    connect(performanceButton, &QPushButton::clicked, this, [this] {
        QDialog dlg(this);
        dlg.setWindowTitle("Performance");
        QFormLayout form(&dlg);
        QComboBox profile, model;
        profile.addItems({"Custom","Eco","Gaming","Quality"});
        for (int i=0; i<cb_modelType->count(); ++i) model.addItem(cb_modelType->itemText(i));
        model.setCurrentIndex(cb_modelType->currentIndex());
        QSpinBox count, stride, hz;
        count.setRange(1,64); count.setValue(useThreads ? threads : 1);
        stride.setRange(1,8); stride.setValue(interval);
        hz.setRange(1,30); hz.setValue(previewRate);
        form.addRow("Preset", &profile);
        form.addRow("Model", &model);
        form.addRow("ONNX CPU threads", &count);
        form.addRow("Detect every N frames", &stride);
        form.addRow("Preview FPS", &hz);
        connect(&profile, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int i){
            if (i<1) return;
            count.setValue(i==1 ? 1 : i==2 ? 2 : 4);
            stride.setValue(i==1 ? 8 : i==2 ? 5 : 2);
            hz.setValue(i==1 ? 5 : i==2 ? 15 : 30);
            model.setCurrentIndex(i==1 ? 3 : i==2 ? 0 : 1);
        });
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        QPushButton test("Auto benchmark");
        QLabel result("Tests the landmark models without a camera.");
        result.setWordWrap(true);
        result.setMinimumWidth(280);
        QProcess process;
        form.addRow(&test);
        form.addRow(&result);
        form.addRow(&buttons);
        connect(&test,&QPushButton::clicked,&dlg,[&]{
            test.setEnabled(false);
            buttons.button(QDialogButtonBox::Ok)->setEnabled(false);
            result.setText("Testing four models with 1, 2 and 4 threads...");
            process.start(QCoreApplication::applicationFilePath(),
                          QStringList{"--benchmark", QString::number(fps_selector->value())});
        });
        connect(&process,&QProcess::errorOccurred,&dlg,[&](QProcess::ProcessError){
            test.setEnabled(true);
            buttons.button(QDialogButtonBox::Ok)->setEnabled(true);
            result.setText("Benchmark could not run. Settings unchanged.");
        });
        connect(&process,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),
                &dlg,[&](int code,QProcess::ExitStatus exitStatus){
            test.setEnabled(true);
            buttons.button(QDialogButtonBox::Ok)->setEnabled(true);
            const auto output = QString::fromLocal8Bit(process.readAllStandardOutput());
            const auto match = QRegularExpression("RECOMMEND ([0-3]) ([124])").match(output);
            if (code || exitStatus != QProcess::NormalExit || !match.hasMatch()) {
                result.setText("No recommendation. Check the models folder.");
                return;
            }
            profile.setCurrentIndex(0);
            model.setCurrentIndex(match.captured(1).toInt());
            count.setValue(match.captured(2).toInt());
            result.setText("Suggested: " + model.currentText() + ", threads: " +
                           match.captured(2) + ". Hover for timings. Press OK, then Apply.");
            result.setToolTip(output);
        });
        connect(&buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
        connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        const auto decision = dlg.exec();
        process.disconnect();
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(2000);
        }
        if (decision == QDialog::Accepted) {
            threads = count.value(); useThreads = true;
            interval = stride.value(); previewRate = hz.value();
            cb_modelType->setCurrentIndex(model.currentIndex());
        }
    });
	QPushButton* btn_defaults = new QPushButton(QString("Restore defaults"), this);
	btn_defaults->setGeometry(10, 375, 170, 34);
	btn_defaults->setToolTip(QString("Restores factory settings, including the face calibration."));
	connect(btn_defaults, &QPushButton::released, this, [this]() {
		QMessageBox box(this);
		box.setIcon(QMessageBox::Question);
		box.setWindowTitle(QString("Restore defaults"));
		box.setText(QString("Restore factory settings?\n\n"
			"Camera, model, distance, FOV, OpenTrack address and the face calibration "
			"will be reset. This cannot be undone."));
		box.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
		box.setDefaultButton(QMessageBox::Cancel);
		if (box.exec() == QMessageBox::Yes && presenter != nullptr)
			presenter->restore_defaults();   // zapisuje i odświeża pola (update_view_state)
	});

	// Ciemny pasek tytułu (Windows 10/11)
	set_dark_title_bar(this);


	connect(btn_apply, SIGNAL(released()), this, SLOT(onApplyClick()));
	connect(btn_calibrate, SIGNAL(released()), this, SLOT(onCalibrateClick()));
}

ConfigWindow::~ConfigWindow()
{}


// Apply: zapisuje ustawienia i zamyka okno.
// Zamknięcie krzyżykiem (X) nic nie zapisuje - przy następnym otwarciu
// pola wracają do ostatnio zapisanych wartości (showEvent).
void ConfigWindow::onApplyClick() {
	parentView->notify((IView*)this);
	this->close();
}

void ConfigWindow::showEvent(QShowEvent* event)
{
	if (has_saved_conf)
		update_view_state(saved_conf);
	QWidget::showEvent(event);
}

QPushButton* ConfigWindow::add_color_row(QWidget* parent, int y, const char* label, std::string* value, const char* tooltip)
{
	QLabel* l = new QLabel(QString(label), parent);
	l->setGeometry(15, y, 115, 26);
	QPushButton* b = new QPushButton(parent);
	b->setGeometry(135, y, 80, 26);
	b->setToolTip(QString(tooltip));
	connect(b, &QPushButton::released, this, [this, b, value, label]() {
		QColor picked = QColorDialog::getColor(QColor(QString::fromStdString(*value)), this, QString("Preview color: %1").arg(label));
		if (picked.isValid())
		{
			*value = picked.name(QColor::HexRgb).toUpper().toStdString();
			paint_color_button(b, *value);
		}
	});
	return b;
}

void ConfigWindow::paint_color_button(QPushButton* btn, const std::string& hex)
{
	if (!btn) return;
	btn->setText(QString());
	btn->setStyleSheet(QString("QPushButton { background-color: %1; border: 1px solid #8a8a8a; border-radius: 4px; }"
		"QPushButton:hover { border: 1px solid #ffffff; }").arg(QString::fromStdString(hex)));
}

void ConfigWindow::onCalibrateClick() {
	calibration_window.show();
}


void ConfigWindow::connect_presenter(IPresenter* presenter)
{
	if (presenter != nullptr)
	{
		this->presenter = presenter;
		this->calibration_window.connect_presenter(presenter);
	}
}

void ConfigWindow::show_tracking_data(ConfigData conf) { }

void ConfigWindow::set_shortcuts(bool enabled) { }

IView* ConfigWindow::get_calibration_window()
{
	return &(this->calibration_window);
}

void ConfigWindow::set_tracking_mode(bool is_tracking)
{
	performanceButton->setDisabled(is_tracking);
    set_enabled(!is_tracking);
}

ConfigData ConfigWindow::get_inputs()
{
	ConfigData conf = ConfigData();
    conf.onnx_num_threads = threads;
    conf.onnx_set_num_threads = useThreads;
    conf.detection_interval = interval;
    conf.preview_fps = previewRate;
	// Gain/exposure nie są już ustawiane z AITracka (sekcja ukryta) - zawsze "auto".
	conf.cam_gain = -1;
	conf.cam_exposure = -1;
	conf.video_fps = fps_selector->value();
	conf.video_width = width_selector->value();
	conf.video_height = height_selector->value();
	conf.selected_camera = input_camera->currentIndex();
	conf.prior_distance = distance_param->text().toDouble();
	conf.camera_fov = fov_param->text().toDouble();
	conf.ip = ip_field->text().toStdString();
	conf.port = port_field->text().toInt();
	conf.use_landmark_stab = check_stabilization_landmarks->isChecked();
	conf.selected_model = cb_modelType->currentIndex();
	conf.autocheck_updates = false;   // sprawdzanie aktualizacji wyłączone
	conf.tracking_shortcut_enabled = check_enable_tracking_shortcut->isChecked();
	conf.color_box = color_box;
	conf.color_points_ok = color_points_ok;
	conf.color_points_rejected = color_points_rejected;

	if (conf.ip.length() == 0)
		conf.ip = std::string("127.0.0.1"); /* default to loopback IPv4 on same computer */
	if (conf.port == 0)
		conf.port = 4242; /* default to opentrack port */

	return conf;
}

void ConfigWindow::update_view_state(ConfigData conf)
{
	saved_conf = conf;
    threads = conf.onnx_num_threads;
    useThreads = conf.onnx_set_num_threads;
    interval = conf.detection_interval;
    previewRate = conf.preview_fps;
	has_saved_conf = true;

	// Sekcja "Custom brightness" jest ukryta - zawsze odznaczona.
	gp_box_image_prefs->setChecked(false);

	fps_selector->setValue(conf.video_fps);
	width_selector->setValue(conf.video_width);
	height_selector->setValue(conf.video_height);
	input_camera->clear();
	for (int  i = 0; i < conf.num_cameras_detected; i++)
		input_camera->addItem(QString("Camera %1").arg(i), i);
	input_camera->setCurrentIndex(conf.selected_camera);

	cb_modelType->clear();
	for (std::string s : conf.model_names)
		cb_modelType->addItem(QString(s.data()));
	cb_modelType->setCurrentIndex(conf.selected_model);

	check_auto_update->setChecked(false);
	check_enable_tracking_shortcut->setChecked(conf.tracking_shortcut_enabled);
	color_box = conf.color_box;
	color_points_ok = conf.color_points_ok;
	color_points_rejected = conf.color_points_rejected;
	paint_color_button(btn_color_box, color_box);
	paint_color_button(btn_color_ok, color_points_ok);
	paint_color_button(btn_color_rejected, color_points_rejected);
	check_stabilization_landmarks->setChecked(conf.use_landmark_stab);
	distance_param->setText(QString::number(conf.prior_distance));
	fov_param->setText(QString::number(conf.camera_fov));


	if (conf.ip != "" || conf.port > 0)
	{
		gp_box_address->setChecked(true);
		ip_field->setText(QString::fromStdString(conf.ip));
		port_field->setText(QString("%1").arg(conf.port));
	}
	else
	{
		gp_box_address->setChecked(false);
		ip_field->setText("");
		port_field->setText("");
	}

}

void ConfigWindow::set_enabled(bool enabled)
{
	this->setEnabled(enabled);
}

void ConfigWindow::show_message(const char* msg, MSG_SEVERITY severity){}

void ConfigWindow::set_visible(bool visible)
{


};
