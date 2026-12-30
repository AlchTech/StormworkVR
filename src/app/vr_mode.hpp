// Chef d'orchestre : relie le jeu, le rendu et le casque, et gere l'activation de la VR.
// Toute erreur VR est journalisee puis la VR est eteinte : le jeu continue.
#pragma once
#include "core/log.hpp"
#include <windows.h>
#include <string>

namespace vr_mode {
// Sans casque : tetes fictives, et vues des deux yeux ecrites dans <prefix>-*.bmp.
void simulate(const std::wstring& prefix);
// Autour du SwapBuffers du jeu, sur son thread de rendu.
void before_swap(HDC dc, Log log);
void after_swap(HDC dc, Log log);
}
