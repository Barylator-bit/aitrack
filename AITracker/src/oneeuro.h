#pragma once

// Filtr One Euro (Casiez, Roussel, Vogel 2012) jako implementacja IFilter.
//
// Idea: przy powolnym ruchu tnie drżenie mocno (niski cutoff), a przy szybkim
// ruchu zwiększa cutoff, żeby nie było opóźnienia. Dzięki temu wygładzanie nie
// "ciągnie" szybkich ruchów głowy tak jak zwykła średnia.
//
// Parametry:
//   min_cutoff - [Hz] mniejszy = mniej drżenia w spoczynku, ale więcej opóźnienia
//   beta       - większy = mniej opóźnienia przy szybkim ruchu (więcej drżenia w ruchu)
//   d_cutoff   - [Hz] wygładzanie prędkości, zwykle 1.0
//
// UWAGA: beta zależy od jednostek danych. Wartość 0.007 to punkt wyjścia dla
// współrzędnych w pikselach. Dla kątów (stopnie) / przesunięć (cm) trzeba ją
// dobrać eksperymentalnie.
//
// Plik jest "header-only": wystarczy go dodać do AITracker/src/ i zrobić #include.

#include "filters.h"

#include <chrono>
#include <cmath>
#include <vector>
#include <algorithm>

class OneEuroFilter : public IFilter
{
private:
	typedef std::chrono::steady_clock Clock;

	int array_size;
	float min_cutoff;
	float beta;
	float d_cutoff;

	std::vector<float> x_prev;   // poprzednia wygładzona wartość
	std::vector<float> dx_prev;  // poprzednia wygładzona prędkość
	bool has_prev;
	Clock::time_point last_time{};
    std::vector<float> saved_x, saved_dx;
    bool saved_valid = false;
    Clock::time_point saved_time{};

	static float smoothing_factor(float cutoff, float dt)
	{
		const float PI = 3.14159265358979f;
		float tau = 1.0f / (2.0f * PI * cutoff);
		return 1.0f / (1.0f + tau / dt);
	}

public:
	OneEuroFilter(int array_size, float min_cutoff = 1.0f, float beta = 0.007f, float d_cutoff = 1.0f) :
		array_size(array_size),
		min_cutoff(min_cutoff),
		beta(beta),
		d_cutoff(d_cutoff),
		x_prev(array_size, 0.0f),
		dx_prev(array_size, 0.0f),
		has_prev(false), saved_x(array_size), saved_dx(array_size)
	{
	}

	// Zapomina historię - następna klatka zostanie przepuszczona bez wygładzania.
	void checkpoint()
    {
        saved_x = x_prev;
        saved_dx = dx_prev;
        saved_time = last_time;
        saved_valid = has_prev;
    }

    void rollback()
    {
        x_prev.swap(saved_x);
        dx_prev.swap(saved_dx);
        last_time = saved_time;
        has_prev = saved_valid;
    }

    void reset()
	{
		has_prev = false;
	}

	void filter(float* in_array, float* out_array) override
	{
		for (int i = 0; i < array_size; ++i)
            if (!std::isfinite(in_array[i])) return;
        Clock::time_point now = Clock::now();
		float dt = std::chrono::duration<float>(now - last_time).count();

		// Pierwsza klatka albo długa przerwa (np. utrata twarzy): zaczynamy od nowa,
		// żeby stary stan nie "ciągnął" wyniku.
		if (!has_prev || dt > 0.5f)
		{
			for (int i = 0; i < array_size; i++)
			{
				x_prev[i] = in_array[i];
				dx_prev[i] = 0.0f;
				out_array[i] = in_array[i];
			}
			has_prev = true;
			last_time = now;
			return;
		}

		if (dt < 1e-4f) dt = 1e-4f;
		last_time = now;

		const float a_d = smoothing_factor(d_cutoff, dt);

		for (int i = 0; i < array_size; i++)
		{
			float x = in_array[i];

			// Wartości nieskończone/NaN przepuszczamy bez zmian i nie psujemy stanu filtra.
			if (!std::isfinite(x))
			{
				out_array[i] = x;
				continue;
			}

			float dx = (x - x_prev[i]) / dt;
			float dx_hat = a_d * dx + (1.0f - a_d) * dx_prev[i];

			float cutoff = min_cutoff + beta * std::fabs(dx_hat);
			float a = smoothing_factor(cutoff, dt);

			float x_hat = a * x + (1.0f - a) * x_prev[i];

			x_prev[i] = x_hat;
			dx_prev[i] = dx_hat;
			out_array[i] = x_hat;   // bezpieczne także gdy in_array == out_array
		}
	}
};
