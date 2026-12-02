#pragma once

#include "../model/Config.h"
//#include "../view/i_view.h"

class IView;

class IPresenter
{
public:
	virtual void toggle_tracking() = 0;
	virtual void save_prefs(const ConfigData& data) = 0;
	virtual void calibrate_face(IView& view) = 0;
	virtual void close_program() = 0;
	// Przywraca ustawienia fabryczne (także kalibrację twarzy) i zapisuje je.
	virtual void restore_defaults() = 0;
};