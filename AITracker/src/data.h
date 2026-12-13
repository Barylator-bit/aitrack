#pragma once
#include <string>

class FaceData
{
public:
	// Yaw, Pitch, Roll
	double rotation[3]{};

	// X, Y, Z
	double translation[3]{};

	// Landmark positions: [[x,y], [x,y], [x,y], ...]
	float landmark_coords[66 * 2]; 

	// Crop position x0, y0, x1, y1
	int face_coords[4]{};

	bool face_detected;

	// true tylko wtedy, gdy solver zwrócił wiarygodną pozycję głowy
	// (do OpenTracka wysyłamy wyłącznie takie pozycje)
	bool pose_valid;

	FaceData();

	std::string to_string();
};

