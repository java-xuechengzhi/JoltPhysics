// Jolt Physics Library (https://github.com/jrouwe/JoltPhysics)
// SPDX-FileCopyrightText: 2026 Jorrit Rouwe
// SPDX-License-Identifier: MIT

#include <TestFramework.h>

#include <Input/OHOS/KeyboardOHOS.h>
#include <Window/ApplicationWindowOHOS.h>

bool KeyboardOHOS::Initialize(ApplicationWindow *inWindow)
{
	mWindow = static_cast<ApplicationWindowOHOS *>(inWindow);
	mWindow->SetKeyCallback([this](EKey inKey, bool inPressed) { OnKeyPressed(inKey, inPressed); });
	return true;
}

void KeyboardOHOS::Shutdown()
{
	if (mWindow != nullptr)
	{
		mWindow->SetKeyCallback({});
		mWindow = nullptr;
	}
}

void KeyboardOHOS::Poll()
{
	for (int i = 0; i < (int)EKey::NumKeys; ++i)
	{
		mKeyPressed[i] = mKeyDown[i] || mKeyPressedLatched[i];
		mKeyPressedLatched[i] = false;
	}
	mKeyBuffer = mPendingKeyBuffer;
	mPendingKeyBuffer.clear();
}

EKey KeyboardOHOS::GetFirstKey()
{
	mCurrentKey = 0;
	return GetNextKey();
}

EKey KeyboardOHOS::GetNextKey()
{
	if (mCurrentKey < mKeyBuffer.size())
		return mKeyBuffer[mCurrentKey++];
	return EKey::Invalid;
}

void KeyboardOHOS::OnKeyPressed(EKey inKey, bool inPressed)
{
	if (inPressed && mPendingKeyBuffer.size() < mPendingKeyBuffer.capacity())
		mPendingKeyBuffer.push_back(inKey);

	mKeyDown[(int)inKey] = inPressed;
	mKeyPressedLatched[(int)inKey] |= inPressed;
}
