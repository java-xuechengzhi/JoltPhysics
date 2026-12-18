// Jolt Physics Library (https://github.com/jrouwe/JoltPhysics)
// SPDX-FileCopyrightText: 2026 Jorrit Rouwe
// SPDX-License-Identifier: MIT

#include <TestFramework.h>

#include <Window/ApplicationWindowOHOS.h>
#include <Utils/Log.h>

JPH_SUPPRESS_WARNINGS_STD_BEGIN
#include <native_window/external_window.h>
#include <time.h>
JPH_SUPPRESS_WARNINGS_STD_END

#include <algorithm>

ApplicationWindowOHOS *ApplicationWindowOHOS::sInstance = nullptr;
void *ApplicationWindowOHOS::sPendingNativeWindow = nullptr;
int ApplicationWindowOHOS::sPendingWidth = 0;
int ApplicationWindowOHOS::sPendingHeight = 0;
bool ApplicationWindowOHOS::sPendingSurfaceReady = false;

// Touch gesture tuning parameters (in pixels)
static constexpr float cLookSensitivity = 0.5f;
static constexpr float cTapMaxMovement = 15.0f;
static constexpr double cTapMaxDuration = 0.3;
static constexpr double cPressDelay = 0.1;
static constexpr double cLongPressDuration = 0.5;

static double sGetTime()
{
	timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return double(ts.tv_sec) + 1.0e-9 * double(ts.tv_nsec);
}

ApplicationWindowOHOS::ApplicationWindowOHOS()
{
	sInstance = this;
}

ApplicationWindowOHOS::~ApplicationWindowOHOS()
{
	if (sInstance == this)
		sInstance = nullptr;
}

void ApplicationWindowOHOS::QueueEvent(const Event &inEvent)
{
	{
		std::lock_guard<std::mutex> lock(mQueueMutex);
		mQueue.push_back(inEvent);
	}
	mQueueCV.notify_one();
}

void ApplicationWindowOHOS::sCacheSurface(void *inNativeWindow, int inWidth, int inHeight)
{
	sPendingNativeWindow = inNativeWindow;
	sPendingWidth = inWidth;
	sPendingHeight = inHeight;
	sPendingSurfaceReady = inNativeWindow != nullptr;
}

void ApplicationWindowOHOS::sCacheSurfaceChanged(int inWidth, int inHeight)
{
	sPendingWidth = inWidth;
	sPendingHeight = inHeight;
}

void ApplicationWindowOHOS::sCacheSurfaceDestroyed()
{
	sPendingNativeWindow = nullptr;
	sPendingSurfaceReady = false;
}

void ApplicationWindowOHOS::sOnSurfaceCreated(void *inNativeWindow, int inWidth, int inHeight)
{
	sCacheSurface(inNativeWindow, inWidth, inHeight);
	ApplicationWindowOHOS *window = sInstance;
	if (window == nullptr)
		return;
	Event e;
	e.mType = Event::Type::SurfaceCreated;
	e.mNativeWindow = inNativeWindow;
	e.mInt0 = inWidth;
	e.mInt1 = inHeight;
	window->QueueEvent(e);
}

void ApplicationWindowOHOS::sOnSurfaceChanged(int inWidth, int inHeight)
{
	sCacheSurfaceChanged(inWidth, inHeight);
	ApplicationWindowOHOS *window = sInstance;
	if (window == nullptr)
		return;
	Event e;
	e.mType = Event::Type::SurfaceChanged;
	e.mInt0 = inWidth;
	e.mInt1 = inHeight;
	window->QueueEvent(e);
}

void ApplicationWindowOHOS::sOnSurfaceDestroyed()
{
	sCacheSurfaceDestroyed();
	ApplicationWindowOHOS *window = sInstance;
	if (window == nullptr)
		return;
	Event e;
	e.mType = Event::Type::SurfaceDestroyed;
	window->QueueEvent(e);
}

void ApplicationWindowOHOS::sOnTouch(int inAction, int inPointerId, float inX, float inY)
{
	ApplicationWindowOHOS *window = sInstance;
	if (window == nullptr)
		return;
	Event e;
	switch (inAction)
	{
	case 0: e.mType = Event::Type::TouchDown; break;
	case 1: e.mType = Event::Type::TouchUp; break;
	case 2: e.mType = Event::Type::TouchMove; break;
	default: e.mType = Event::Type::TouchCancel; break;
	}
	e.mInt0 = inPointerId;
	e.mFloat0 = inX;
	e.mFloat1 = inY;
	window->QueueEvent(e);
}

void ApplicationWindowOHOS::sOnKey(int inKey, bool inPressed)
{
	ApplicationWindowOHOS *window = sInstance;
	if (window == nullptr)
		return;
	Event e;
	e.mType = Event::Type::Key;
	e.mInt0 = inKey;
	e.mBool0 = inPressed;
	window->QueueEvent(e);
}


void ApplicationWindowOHOS::sOnZoom(float inDelta)
{
	ApplicationWindowOHOS *window = sInstance;
	if (window == nullptr)
		return;
	Event e;
	e.mType = Event::Type::Zoom;
	e.mFloat0 = inDelta;
	window->QueueEvent(e);
}

void ApplicationWindowOHOS::sRequestQuit()
{
	ApplicationWindowOHOS *window = sInstance;
	if (window == nullptr)
		return;
	window->mQuitRequested = true;
	Event e;
	e.mType = Event::Type::Quit;
	window->QueueEvent(e);
}

void ApplicationWindowOHOS::Initialize(const char *inTitle)
{
	// The XComponent surface may have been created before this window object existed.
	// Adopt the cached state so we don't miss it.
	if (sPendingSurfaceReady && sPendingNativeWindow != nullptr)
	{
		mNativeWindow = static_cast<OHNativeWindow *>(sPendingNativeWindow);
		mSurfaceWidth = sPendingWidth;
		mSurfaceHeight = sPendingHeight;
		mWindowWidth = mSurfaceWidth > 0? mSurfaceWidth : mWindowWidth;
		mWindowHeight = mSurfaceHeight > 0? mSurfaceHeight : mWindowHeight;
		mSurfaceReady = true;
	}

	// Wait until the XComponent surface has been created
	while (!mSurfaceReady && !mQuitRequested)
		ProcessEvents(true);
}

void ApplicationWindowOHOS::MainLoop(ApplicationWindow::RenderCallback inRenderCallback)
{
	mRenderCallback = inRenderCallback;

	while (!mQuitRequested)
	{
		ProcessEvents(!mSurfaceReady);

		if (!mSurfaceReady || mNativeWindow == nullptr || mQuitRequested)
			continue;

		UpdateGesture(sGetTime());

		if (!mRenderCallback())
		{
			mQuitRequested = true;
			break;
		}
	}

	mRenderCallback = {};
}

void ApplicationWindowOHOS::ProcessEvents(bool inBlock)
{
	if (inBlock)
	{
		std::unique_lock<std::mutex> lock(mQueueMutex);
		mQueueCV.wait(lock, [this]() { return !mQueue.empty() || mQuitRequested; });
	}

	// Drain all currently queued events
	for (;;)
	{
		Event e;
		{
			std::lock_guard<std::mutex> lock(mQueueMutex);
			if (mQueue.empty())
				break;
			e = mQueue.front();
			mQueue.pop_front();
		}
		HandleEvent(e);
	}
}

void ApplicationWindowOHOS::HandleEvent(const Event &inEvent)
{
	switch (inEvent.mType)
	{
	case Event::Type::SurfaceCreated:
		mNativeWindow = static_cast<OHNativeWindow *>(inEvent.mNativeWindow);
		mSurfaceWidth = inEvent.mInt0;
		mSurfaceHeight = inEvent.mInt1;
		mWindowWidth = mSurfaceWidth;
		mWindowHeight = mSurfaceHeight;
		mSurfaceReady = true;
		Trace("Surface created: %dx%d", mSurfaceWidth, mSurfaceHeight);
		if (mSurfaceCallback)
			mSurfaceCallback(true);
		OnWindowResized(mWindowWidth, mWindowHeight);
		break;

	case Event::Type::SurfaceChanged:
		mSurfaceWidth = inEvent.mInt0;
		mSurfaceHeight = inEvent.mInt1;
		mWindowWidth = mSurfaceWidth;
		mWindowHeight = mSurfaceHeight;
		Trace("Surface changed: %dx%d", mSurfaceWidth, mSurfaceHeight);
		OnWindowResized(mWindowWidth, mWindowHeight);
		break;

	case Event::Type::SurfaceDestroyed:
		CancelGesture();
		mSurfaceReady = false;
		if (mSurfaceCallback)
			mSurfaceCallback(false);
		mNativeWindow = nullptr;
		break;

	case Event::Type::Key:
		OnKey(EKey(inEvent.mInt0), inEvent.mBool0);
		break;

	case Event::Type::TouchDown:
	case Event::Type::TouchUp:
	case Event::Type::TouchMove:
	case Event::Type::TouchCancel:
	{
		// Update the active touch list
		int id = inEvent.mInt0;
		Point pos { inEvent.mFloat0, inEvent.mFloat1 };
		bool found = false;
		size_t idx = 0;
		for (size_t i = 0; i < mTouches.size(); ++i)
			if (mTouchIds[i] == id)
			{
				found = true;
				idx = i;
				break;
			}

		if (inEvent.mType == Event::Type::TouchDown)
		{
			if (!found && mTouches.size() < mTouches.capacity())
			{
				mTouchIds.push_back(id);
				mTouches.push_back(pos);
			}
		}
		else if (inEvent.mType == Event::Type::TouchMove)
		{
			if (found)
				mTouches[idx] = pos;
		}
		else // Up or cancel
		{
			if (found)
			{
				mTouchIds.erase(mTouchIds.begin() + idx);
				mTouches.erase(mTouches.begin() + idx);
			}
		}

		double time = sGetTime();
		if (inEvent.mType == Event::Type::TouchDown)
			TouchesBegan(mTouches, time);
		else if (inEvent.mType == Event::Type::TouchMove)
			TouchesMoved(mTouches);
		else if (inEvent.mType == Event::Type::TouchUp)
			TouchesEnded(mTouches, time, false);
		else
			TouchesEnded(mTouches, time, true);
		break;
	}

	case Event::Type::Zoom:
		OnZoom(inEvent.mFloat0);
		break;

	case Event::Type::Quit:
		mQuitRequested = true;
		break;
	}
}

void ApplicationWindowOHOS::UpdateWindowSize(bool inNotify)
{
	if (inNotify)
		OnWindowResized(mWindowWidth, mWindowHeight);
}

OHNativeWindow *ApplicationWindowOHOS::GetNativeWindow() const
{
	return mNativeWindow;
}

ApplicationWindowOHOS::Point ApplicationWindowOHOS::sCentroid(const Points &inTouches)
{
	Point c;
	for (const Point &p : inTouches)
	{
		c.mX += p.mX;
		c.mY += p.mY;
	}
	if (!inTouches.empty())
	{
		c.mX /= float(inTouches.size());
		c.mY /= float(inTouches.size());
	}
	return c;
}

void ApplicationWindowOHOS::SendMousePosition(const Point &inPos)
{
	OnMouseMoved(int(inPos.mX), int(inPos.mY));
}

void ApplicationWindowOHOS::SendPress()
{
	mPressPending = false;
	OnMouseButton(true);
}

void ApplicationWindowOHOS::TapKey(EKey inKey)
{
	OnKey(inKey, true);
	OnKey(inKey, false);
}

void ApplicationWindowOHOS::UpdateGesture(double inTime)
{
	double gesture_duration = inTime - mGestureStartTime;
	if (mPressPending && gesture_duration > cPressDelay)
		SendPress();

	if (mGesture == EGesture::OneFinger && !mGestureMoved && !mLongPress && gesture_duration > cLongPressDuration)
	{
		mLongPress = true;
		OnKey(EKey::Space, true);
	}
}

float ApplicationWindowOHOS::sPinchDistance(const Points &inTouches)
{
	if (inTouches.size() < 2)
		return 0.0f;
	return sqrt(Square(inTouches[0].mX - inTouches[1].mX) + Square(inTouches[0].mY - inTouches[1].mY));
}

void ApplicationWindowOHOS::TouchesBegan(const Points &inActive, double inTime)
{
	if (inActive.empty())
		return;

	if (mGesture == EGesture::None)
	{
		mGestureStartTime = inTime;
		mGestureMaxTouches = 0;
		mGestureMoved = false;
	}

	mGestureMaxTouches = max(mGestureMaxTouches, uint(inActive.size()));

	if (inActive.size() == 1 && mGesture == EGesture::None)
	{
		mGesture = EGesture::OneFinger;
		mLastPos = mGestureStartPos = inActive[0];
		mDeltaRemainderX = mDeltaRemainderY = 0.0f;
		SendMousePosition(mLastPos);
		mPressPending = true;
	}
	else if (inActive.size() > 1)
	{
		if (mGesture == EGesture::OneFinger)
		{
			if (!mPressPending)
			{
				OnMouseMoved(-1, -1);
				OnMouseButton(false);
			}
			mPressPending = false;
			if (mLongPress)
			{
				mLongPress = false;
				OnKey(EKey::Space, false);
			}
		}
		mGesture = EGesture::MultiFinger;
		mGestureStartPos = mLastPos = sCentroid(inActive);
		mLastPinchDistance = sPinchDistance(inActive);
	}
}

void ApplicationWindowOHOS::TouchesMoved(const Points &inActive)
{
	if (inActive.empty())
		return;

	switch (mGesture)
	{
	case EGesture::OneFinger:
	{
		const Point &pos = inActive[0];
		if (sqrt(Square(pos.mX - mGestureStartPos.mX) + Square(pos.mY - mGestureStartPos.mY)) > cTapMaxMovement)
		{
			mGestureMoved = true;
			if (mPressPending)
				SendPress();
		}
		float dx = cLookSensitivity * (mLastPos.mX - pos.mX) + mDeltaRemainderX;
		float dy = cLookSensitivity * (mLastPos.mY - pos.mY) + mDeltaRemainderY;
		int idx = int(dx), idy = int(dy);
		mDeltaRemainderX = dx - float(idx);
		mDeltaRemainderY = dy - float(idy);
		OnMouseDelta(idx, idy);
		SendMousePosition(pos);
		mLastPos = pos;
	}
	break;

	case EGesture::MultiFinger:
	{
		Point pos = sCentroid(inActive);
		if (sqrt(Square(pos.mX - mGestureStartPos.mX) + Square(pos.mY - mGestureStartPos.mY)) > cTapMaxMovement)
			mGestureMoved = true;
		OnPan(pos.mX - mLastPos.mX, pos.mY - mLastPos.mY);
		mLastPos = pos;

		float pinch = sPinchDistance(inActive);
		if (mLastPinchDistance > 0.0f && pinch > 0.0f)
			OnZoom((pinch - mLastPinchDistance) * 0.5f);
		mLastPinchDistance = pinch;
	}
	break;

	case EGesture::None:
		break;
	}
}

void ApplicationWindowOHOS::TouchesEnded(const Points &inActive, double inTime, bool inCancelled)
{
	switch (mGesture)
	{
	case EGesture::OneFinger:
		if (inActive.empty())
		{
			if (mPressPending && !inCancelled)
				SendPress();
			if (!mPressPending)
				OnMouseButton(false);
			mPressPending = false;
			if (mLongPress)
			{
				mLongPress = false;
				OnKey(EKey::Space, false);
			}
			mGesture = EGesture::None;
			mLastPinchDistance = 0.0f;
		}
		break;

	case EGesture::MultiFinger:
		if (inActive.empty())
		{
			if (!inCancelled && !mGestureMoved && mGestureMaxTouches == 2 && inTime - mGestureStartTime < cTapMaxDuration)
				TapKey(EKey::Escape);
			mGesture = EGesture::None;
		}
		else
		{
			mGestureStartPos = mLastPos = sCentroid(inActive);
		}
		break;

	case EGesture::None:
		break;
	}
}

void ApplicationWindowOHOS::CancelGesture()
{
	TouchesEnded(Points(), sGetTime(), true);
}
