// Stand-in for VideoVlcComponent, built with -DNO_VLC=ON.
//
// There is no video decoder in this build: the component keeps the layout and
// theme behaviour of a video element but only ever shows its static snapshot.

#include "components/VideoVlcComponent.h"

#include "ThemeData.h"

libvlc_instance_t* VideoVlcComponent::mVLC = nullptr;

void VideoVlcComponent::init()
{
}

VideoVlcComponent::VideoVlcComponent(Window* window) : VideoComponent(window),
	mIsParsing(false), mMedia(nullptr), mMediaPlayer(nullptr), mContext(nullptr),
	mEffect(VideoVlcFlags::VideoVlcEffect::BUMP), mColorShift(0xFFFFFFFF), mElapsed(0),
	mCurrentLoop(0), mLoops(-1), mLinearSmooth(false), mSaturation(1.0f),
	mTopLeftCrop(0.0f, 0.0f), mBottomRightCrop(1.0f, 1.0f)
{
}

VideoVlcComponent::~VideoVlcComponent()
{
}

void VideoVlcComponent::render(const Transform4x4f& parentTrans)
{
	if (!isShowing() || !isVisible())
		return;

	// The base class draws the snapshot.
	VideoComponent::render(parentTrans);
}

void VideoVlcComponent::setResize(float width, float height)
{
	mTargetSize = Vector2f(width, height);
	mSize = mTargetSize;
	mTargetIsMax = false;
	mTargetIsMin = false;
	mStaticImage.setMaxSize(width, height);
}

void VideoVlcComponent::setMaxSize(float width, float height)
{
	mTargetSize = Vector2f(width, height);
	mSize = mTargetSize;
	mTargetIsMax = true;
	mTargetIsMin = false;
	mStaticImage.setMaxSize(width, height);
}

void VideoVlcComponent::setMinSize(float width, float height)
{
	mTargetSize = Vector2f(width, height);
	mSize = mTargetSize;
	mTargetIsMax = false;
	mTargetIsMin = true;
	mStaticImage.setMaxSize(width, height);
}

Vector2f VideoVlcComponent::getSize() const
{
	return GuiComponent::getSize();
}

void VideoVlcComponent::applyTheme(const std::shared_ptr<ThemeData>& theme, const std::string& view, const std::string& element, unsigned int properties)
{
	VideoComponent::applyTheme(theme, view, element, properties);
}

void VideoVlcComponent::update(int deltaTime)
{
	mElapsed += deltaTime;
	VideoComponent::update(deltaTime);
}

void VideoVlcComponent::setColorShift(unsigned int color)
{
	mColorShift = color;
}

void VideoVlcComponent::onShow()
{
	VideoComponent::onShow();
	mStaticImage.onShow();
}

ThemeData::ThemeElement::Property VideoVlcComponent::getProperty(const std::string name)
{
	return VideoComponent::getProperty(name);
}

void VideoVlcComponent::setProperty(const std::string name, const ThemeData::ThemeElement::Property& value)
{
	VideoComponent::setProperty(name, value);
}

void VideoVlcComponent::setSaturation(float saturation)
{
	mSaturation = saturation;
}

void VideoVlcComponent::setRoundCorners(float value)
{
	VideoComponent::setRoundCorners(value);
}

void VideoVlcComponent::onSizeChanged()
{
	VideoComponent::onSizeChanged();
}

void VideoVlcComponent::onPaddingChanged()
{
	VideoComponent::onPaddingChanged();
}

void VideoVlcComponent::onVideoStarted()
{
	VideoComponent::onVideoStarted();
}

void VideoVlcComponent::startVideo()
{
	// Nothing to decode: the snapshot stays on screen.
}

void VideoVlcComponent::stopVideo()
{
}

void VideoVlcComponent::pauseVideo()
{
}

void VideoVlcComponent::resumeVideo()
{
}

bool VideoVlcComponent::isPaused()
{
	return false;
}

void VideoVlcComponent::handleLooping()
{
}
