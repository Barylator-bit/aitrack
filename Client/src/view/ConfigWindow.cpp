#include "ConfigWindow.h"
#include <string>

#include <QDesktopServices>
#include <QUrl>
#include <QPushButton>
#include <QMessageBox>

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

	// 3) Automatyczne sprawdzanie aktualizacji - na razie wyłączone i ukryte.
	check_auto_update->setChecked(false);
	check_auto_update->hide();

	// 4) Przywracanie ustawień fabrycznych - obok Apply (Apply zwężony).
	btn_apply->setGeometry(190, 375, 360, 34);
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
	set_enabled(!is_tracking);
}

ConfigData ConfigWindow::get_inputs()
{
	ConfigData conf = ConfigData();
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

	if (conf.ip.length() == 0)
		conf.ip = std::string("127.0.0.1"); /* default to loopback IPv4 on same computer */
	if (conf.port == 0)
		conf.port = 4242; /* default to opentrack port */

	return conf;
}

void ConfigWindow::update_view_state(ConfigData conf)
{
	saved_conf = conf;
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
