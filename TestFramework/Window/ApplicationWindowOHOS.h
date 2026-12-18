// Jolt Physics Library (https://github.com/jrouwe/JoltPhysics)
// SPDX-FileCopyrightText: 2026 Jorrit Rouwe
// SPDX-License-Identifier: MIT

#pragma once

#include <Window/ApplicationWindow.h>
#include <Input/Keyboard.h>
#include <Jolt/Core/StaticArray.h>

#include <mutex>
#include <condition_variable>
#include <atomic>
#include <deque>

#include <native_window/external_window.h> // OHNativeWindow typedef

/// Responsible for opening the main window on HarmonyOS (OHOS).
///
/// The ArkTS side owns an XComponent. Its NAPI callbacks feed surface and
/// touch events into this class through the static sOnSurface*/sOnTouch*
/// functions. Events are queued (thread safe) and consumed by the render
/// thread inside MainLoop, so Samples and all tests remain unchanged.
///
/// Touch input is translated into mouse and keyboard input exactly like the
/// Android port:
/// - One finger: Moves the mouse cursor and holds the left mouse button
/// - One finger long press: Holds Space (drags the object under the cursor)
/// - Two finger drag: Moves the camera (Mouse::GetPanDX / GetPanDY)
/// - Two finger tap: Presses Escape (toggles the menu / goes back one level)
class ApplicationWindowOHOS : public ApplicationWindow
{
public:
	/// Constructor
									ApplicationWindowOHOS();

	/// Destructor
	virtual							~ApplicationWindowOHOS() override;

	/// Get the singleton (created by the NAPI entry point)
	static ApplicationWindowOHOS *	sGet()							{ return sInstance; }

	/// Cache the surface state before the window object exists (the XComponent
	/// surface can be created before the render thread constructs the window).
	static void						sCacheSurface(void *inNativeWindow, int inWidth, int inHeight);
	static void						sCacheSurfaceChanged(int inWidth, int inHeight);
	static void						sCacheSurfaceDestroyed();

	/// Called from the NAPI/XComponent side (any thread): surface lifecycle
	static void						sOnSurfaceCreated(void *inNativeWindow, int inWidth, int inHeight);
	static void						sOnSurfaceChanged(int inWidth, int inHeight);
	static void						sOnSurfaceDestroyed();

	/// Called from the NAPI/XComponent side (any thread): touch events
	/// inAction: 0=down, 1=up, 2=move, 3=cancel. inPointerId identifies the finger.
	static void						sOnTouch(int inAction, int inPointerId, float inX, float inY);

	/// Called from the NAPI side (any thread): key down/up (EKey value)
	static void						sOnKey(int inKey, bool inPressed);
	static void						sOnZoom(float inDelta);

	/// Request the render loop to stop
	static void						sRequestQuit();

	/// Initialize the window (waits until the XComponent surface has been created)
	virtual void					Initialize(const char *inTitle) override;

	/// Enter the main loop and keep rendering frames until the application is terminated
	virtual void					MainLoop(ApplicationWindow::RenderCallback inRenderCallback) override;

	/// Access to the native window (OHNativeWindow*), can be null in the background
	OHNativeWindow *				GetNativeWindow() const;

	/// Size of the surface that we render to (in pixels)
	int								GetSurfaceWidth() const					{ return mSurfaceWidth; }
	int								GetSurfaceHeight() const				{ return mSurfaceHeight; }

	/// Subscribe to surface callbacks
	using SurfaceCallback = function<void(bool)>;							///< Called with false before the native window is destroyed, with true after it is recreated
	void							SetSurfaceCallback(SurfaceCallback inCallback) { mSurfaceCallback = inCallback; }

	/// Subscribe to mouse callbacks
	using MouseMovedCallback = function<void(int, int)>;
	using MouseDeltaCallback = function<void(int, int)>;
	using MouseButtonCallback = function<void(bool)>;
	using PanCallback = function<void(float, float)>;
	using ZoomCallback = function<void(float)>;
	void							SetMouseMovedCallback(MouseMovedCallback inCallback) { mMouseMovedCallback = inCallback; }
	void							SetMouseDeltaCallback(MouseDeltaCallback inCallback) { mMouseDeltaCallback = inCallback; }
	void							SetMouseButtonCallback(MouseButtonCallback inCallback) { mMouseButtonCallback = inCallback; }
	void							SetPanCallback(PanCallback inCallback)	{ mPanCallback = inCallback; }
	void							SetZoomCallback(ZoomCallback inCallback)	{ mZoomCallback = inCallback; }

	/// Subscribe to key callbacks
	using KeyCallback = function<void(EKey, bool)>;
	void							SetKeyCallback(KeyCallback inCallback)	{ mKeyCallback = inCallback; }

private:
	/// Position of a touch (in pixels)
	struct Point
	{
		float						mX = 0.0f;
		float						mY = 0.0f;
	};

	using Points = StaticArray<Point, 16>;

	enum class EGesture
	{
		None,
		OneFinger,
		MultiFinger
	};

	/// An event queued from the UI thread
	struct Event
	{
		enum class Type { SurfaceCreated, SurfaceChanged, SurfaceDestroyed, TouchDown, TouchUp, TouchMove, TouchCancel, Key, Quit, Zoom };
		Type						mType;
		void *						mNativeWindow = nullptr;
		int							mInt0 = 0;
		int							mInt1 = 0;
		float						mFloat0 = 0.0f;
		float						mFloat1 = 0.0f;
		bool						mBool0 = false;
	};

	void							QueueEvent(const Event &inEvent);
	void							ProcessEvents(bool inBlock);
	void							HandleEvent(const Event &inEvent);
	void							UpdateWindowSize(bool inNotify);

	void							OnMouseMoved(int inX, int inY)			{ if (mMouseMovedCallback) mMouseMovedCallback(inX, inY); }
	void							OnMouseDelta(int inDX, int inDY)		{ if (mMouseDeltaCallback) mMouseDeltaCallback(inDX, inDY); }
	void							OnMouseButton(bool inPressed)			{ if (mMouseButtonCallback) mMouseButtonCallback(inPressed); }
	void							OnPan(float inDX, float inDY)			{ if (mPanCallback) mPanCallback(inDX, inDY); }
	void							OnZoom(float inDelta)				{ if (mZoomCallback) mZoomCallback(inDelta); }
	void							OnKey(EKey inKey, bool inPressed)		{ if (mKeyCallback) mKeyCallback(inKey, inPressed); }

	void							UpdateGesture(double inTime);
	void							TouchesBegan(const Points &inActive, double inTime);
	void							TouchesMoved(const Points &inActive);
	void							TouchesEnded(const Points &inActive, double inTime, bool inCancelled);
	void							CancelGesture();
	void							SendMousePosition(const Point &inPos);
	void							SendPress();
	void							TapKey(EKey inKey);
	static Point					sCentroid(const Points &inTouches);
	static float					sPinchDistance(const Points &inTouches);

	static ApplicationWindowOHOS *	sInstance;

	// Cached surface state (set by NAPI callbacks, consumed by Initialize)
	static void *					sPendingNativeWindow;
	static int						sPendingWidth;
	static int						sPendingHeight;
	static bool						sPendingSurfaceReady;

	// Event queue shared between the UI thread (producer) and render thread (consumer)
	std::mutex						mQueueMutex;
	std::condition_variable			mQueueCV;
	std::deque<Event>				mQueue;

	std::atomic<bool>				mQuitRequested { false };
	std::atomic<bool>				mSurfaceReady { false };

	// Surface state
	OHNativeWindow *				mNativeWindow = nullptr;
	int								mSurfaceWidth = 0;
	int								mSurfaceHeight = 0;

	// Current active touches (pointer id -> position)
	StaticArray<Point, 16>			mTouches;
	StaticArray<int, 16>			mTouchIds;

	// Callbacks
	ApplicationWindow::RenderCallback mRenderCallback;
	SurfaceCallback					mSurfaceCallback;
	MouseMovedCallback				mMouseMovedCallback;
	MouseDeltaCallback				mMouseDeltaCallback;
	MouseButtonCallback				mMouseButtonCallback;
	PanCallback						mPanCallback;
	ZoomCallback						mZoomCallback;
	KeyCallback						mKeyCallback;

	// Gesture state
	EGesture						mGesture = EGesture::None;
	double							mGestureStartTime = 0.0;
	uint							mGestureMaxTouches = 0;
	bool							mGestureMoved = false;
	bool							mPressPending = false;
	Point							mGestureStartPos;
	Point							mLastPos;
	float							mDeltaRemainderX = 0.0f;
	float							mDeltaRemainderY = 0.0f;
	float							mLastPinchDistance = 0.0f;
	bool							mLongPress = false;
};
