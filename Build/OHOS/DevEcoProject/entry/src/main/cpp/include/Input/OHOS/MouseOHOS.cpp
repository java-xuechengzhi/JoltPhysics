// Jolt Physics Library (https://github.com/jrouwe/JoltPhysics)
// SPDX-FileCopyrightText: 2026 Jorrit Rouwe
// SPDX-License-Identifier: MIT

#include <TestFramework.h>

#include <Input/OHOS/MouseOHOS.h>
#include <Window/ApplicationWindowOHOS.h>

bool MouseOHOS::Initialize(ApplicationWindow *inWindow)
{
	mWindow = static_cast<ApplicationWindowOHOS *>(inWindow);

	// Install listeners for mouse callbacks
	mWindow->SetMouseMovedCallback([this](int inX, int inY) { mX = inX; mY = inY; });
	mWindow->SetMouseDeltaCallback([this](int inDX, int inDY) { mDeltaXAcc += inDX; mDeltaYAcc += inDY; });
	mWindow->SetPanCallback([this](float inDX, float inDY) { mPanXAcc += inDX; mPanYAcc += inDY; });
	mWindow->SetZoomCallback([this](float inZoom) { mZoomAcc += inZoom; });
	mWindow->SetMouseButtonCallback([this](bool inPressed) {
		mLeftDown = inPressed;
		mLeftPressedLatched |= inPressed;
	});

	return true;
}

void MouseOHOS::Shutdown()
{
	if (mWindow != nullptr)
	{
		mWindow->SetMouseMovedCallback({});
		mWindow->SetMouseDeltaCallback({});
		mWindow->SetPanCallback({});
		mWindow->SetZoomCallback({});
		mWindow->SetMouseButtonCallback({});
		mWindow = nullptr;
	}
}

void MouseOHOS::Poll()
{
	mDeltaX = mDeltaXAcc;
	mDeltaY = mDeltaYAcc;

	mDeltaXAcc = 0;
	mDeltaYAcc = 0;

	mPanX = mPanXAcc;
	mPanY = mPanYAcc;
	mPanXAcc = 0.0f;
	mPanYAcc = 0.0f;

	mZoom = mZoomAcc;
	mZoomAcc = 0.0f;

	// The button counts as pressed if it is currently pressed or if it was pressed since the last poll
	mLeftPressed = mLeftDown || mLeftPressedLatched;
	mLeftPressedLatched = false;
}
