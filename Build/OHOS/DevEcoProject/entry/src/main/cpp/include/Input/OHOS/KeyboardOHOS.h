// Jolt Physics Library (https://github.com/jrouwe/JoltPhysics)
// SPDX-FileCopyrightText: 2026 Jorrit Rouwe
// SPDX-License-Identifier: MIT

#pragma once

#include <Input/Keyboard.h>
#include <Jolt/Core/StaticArray.h>

class ApplicationWindowOHOS;

/// Keyboard interface for HarmonyOS. Mirrors KeyboardAndroid (touch emulation
/// keys come from ApplicationWindowOHOS and a hardware keyboard can feed keys
/// through ApplicationWindowOHOS::sOnKey).
class KeyboardOHOS : public Keyboard
{
public:
	virtual bool					Initialize(ApplicationWindow *inWindow) override;
	virtual void					Shutdown() override;
	virtual void					Poll() override;
	virtual bool					IsKeyPressed(EKey inKey) const override		{ return mKeyPressed[(int)inKey]; }
	virtual EKey					GetFirstKey() override;
	virtual EKey					GetNextKey() override;

private:
	void							OnKeyPressed(EKey inKey, bool inPressed);

	ApplicationWindowOHOS *			mWindow = nullptr;
	bool							mKeyPressed[(int)EKey::NumKeys] = { };
	bool							mKeyDown[(int)EKey::NumKeys] = { };
	bool							mKeyPressedLatched[(int)EKey::NumKeys] = { };
	StaticArray<EKey, 128>			mPendingKeyBuffer;
	StaticArray<EKey, 128>			mKeyBuffer;
	uint							mCurrentKey = 0;
};
