#pragma once

#include <SDL2/SDL.h>

namespace HAL::Touch {

// Touch controls played as a mouse: the fingers are turned into the mouse SDL
// already reports, so everything that reads the mouse works unchanged.
//
//   tap                   a left click where the finger went down
//   hold still a moment   a right click there; the phone ticks to say so
//   drag one finger       a left drag: a box round units, a wall laid out
//   drag two fingers      the map, moving under them
//
// While something is being aimed -- a building waiting to be placed, an order
// waiting for its target -- the finger moves the pointer instead and lifting
// it clicks there, so a building can be seen and slid into place first.

// Turns the controls on, before SDL starts (Android, Switch): SDL stops making
// its own mouse out of the first finger. Left off, every call here does
// nothing.
void Enable();
bool Enabled();

// A finger, or the controls' hold timer going off: true when the event was the
// controls' and has been dealt with.
bool Handle(const SDL_Event& event);

// How far two fingers have dragged the map since the last call, in the frame's
// pixels.
void TakePan(float& dx, float& dy);

// How far two fingers have pinched since the last call, as a zoom factor
// (above 1 spread apart, below drawn together; 1 for none), and the window
// point between them.
void TakeZoom(float& factor, float& x, float& y);

// Set once a frame by the game: whether the next touch aims.
void SetAiming(bool aiming);

// Where the minimap's well is on screen, in window pixels. A long press there
// is an order, not a view jump.
void SetMinimapRect(int x, int y, int w, int h);

// The world's tap button: right for orders, left for selecting. The interface
// bands always take a left click.
void SetHudBands(int top, int panel);
void SetUiOnly(bool ui_only);
void SetUiButtonRect(int x, int y, int w, int h);
void SetShiftButtonRect(int x, int y, int w, int h);
bool ShiftHeld();
void ToggleShift();
void ReleaseButtons();
void UseLeftButton();
void UseRightButton();
void SetAttackMoveMode(bool on);
void SetSimulatedMouse(bool on);
// The touchpad cursor when simulated mouse mode owns it.
bool SimulatedCursor(float& x, float& y);
bool SimulatedMouseActive();
void SetGroupButtonRect(int index, int x, int y, int w, int h);
// The open map strip between the bottom-bar blocks, above the groups.
void SetWorldGapRect(int x, int y, int w, int h);
bool InWorldGap(float x, float y);
// Forgets every finger, mode and cached part rect; the next screen starts
// with a clean slate.
void Reset();
Uint8 WorldButton();
void ToggleWorldButton();

// A world tap the touch controls decided on: the game turns it into an order
// without going through SDL's mouse layer.
bool TakeWorldTap(float& x, float& y, bool& right);

// Whether the pointer is a mouse's: one is plugged in, as the system tells it
// (Android), or a controller's stick moved the pointer last (hal/Pointer); a
// machine without the controls is taken to have one. Edge scrolling needs
// one: a finger leaves the pointer where it lifted, which may well be on an
// edge.
bool MouseAttached();

} // namespace HAL::Touch
