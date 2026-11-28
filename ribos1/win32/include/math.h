/* RibOS - the C library's maths, as msvcrt.dll has it */
#pragma once
#define _CRTIMP __declspec(dllimport)
#define M_PI 3.14159265358979323846
_CRTIMP double sin(double x);
_CRTIMP double cos(double x);
_CRTIMP double tan(double x);
_CRTIMP double atan(double x);
_CRTIMP double atan2(double y, double x);
_CRTIMP double sqrt(double x);
_CRTIMP double pow(double x, double y);
_CRTIMP double exp(double x);
_CRTIMP double log(double x);
_CRTIMP double fabs(double x);
_CRTIMP double floor(double x);
_CRTIMP double ceil(double x);
_CRTIMP double fmod(double a, double b);
