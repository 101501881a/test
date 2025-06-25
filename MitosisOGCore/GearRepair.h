#pragma once
#include <windows.h>
#include <vector>
#include <unordered_map>
#include <array>

// Coordinates for gear repair (can be adjusted as needed)
struct GearRepairCoords {
    // Detection coordinates - where to check if gear needs repair
    int equipment1X;  // X coordinate for equipment1 detection
    int equipment1Y;  // Y coordinate for equipment1 detection
    int equipment2X;  // X coordinate for equipment2 detection
    int equipment2Y;  // Y coordinate for equipment2 detection
    int equipment3X;  // X coordinate for equipment3 detection
    int equipment3Y;  // Y coordinate for equipment3 detection

    // Repair action coordinates
    int repairButtonX;    // X coordinate for repair button
    int repairButtonY;    // Y coordinate for repair button
    int closeNotifX;      // X coordinate for close notification button
    int closeNotifY;      // Y coordinate for close notification button
    int backButtonX;      // X coordinate for back button
    int backButtonY;      // Y coordinate for back button

    // Screen resolution information
    int screenWidth;
    int screenHeight;
};

// Checks if gear needs repair by looking at specified coordinates
bool DetectBrokenGear(HWND hwnd, const GearRepairCoords& coords, bool& equip1Broken, bool& equip2Broken, bool& equip3Broken);

// Initialize default gear repair coordinates scaled to the given window size
GearRepairCoords GetDefaultGearRepairCoords(HWND hwnd);

// Check and repair gear on all instances
void DoRepairAllGear(HWND mainWindow);

// Start the automatic gear repair detection process
void StartGearDetection(HWND mainWindow);

// Stop the automatic gear repair detection process
void StopGearDetection();

// Check if the detection is running
bool IsGearDetectionRunning();

// For debugging the pixel color at the equipment points
COLORREF GetDebugPixelColor(HWND hwnd, int x, int y);
// Get the average color around a point using a square radius
COLORREF GetAveragePixelColor(HWND hwnd, int x, int y, int radius);