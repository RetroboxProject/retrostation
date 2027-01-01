#include "AsyncNotificationComponent.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "LocaleES.h"
#include "Window.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"
#ifdef __ANDROID__
#include "platform/android/AndroidBridge.h"
#endif
#include <algorithm>
#include <cmath>

static const int OPACITY = 242; // (a little of what is behind)

#define PADDING_PX  (Renderer::getScreenWidth() * 0.01f * UiMetrics::scale())

AsyncNotificationComponent::AsyncNotificationComponent(Window* window, bool actionLine)
	: GuiComponent(window)
{
	mRunning = true;
	mFadeTime = 0;
	mFadeOut = 0;
	mFadeOutOpacity = 255;
	mPercent = -1;
	mClosing = false;
	mDirty = true;
	mDuration = 0;
	mLife = 0;
	mBarX = mBarY = mBarW = mBarH = 0;
	mMeter = false;

	auto theme = ThemeData::getMenuTheme();

	// (the same size wherever it comes up)
	const std::shared_ptr<Font> bodyFont = UiMetrics::uiFont(UiMetrics::NOTIFICATION * UiMetrics::scale());

	// Note : Don't localize this text -> It is only used to guess width calculation for the component.
	mMinTextWidth = bodyFont->sizeText("TEXT FOR SIZE CALCULATION TEST").x();
	mStdTextWidth = mMinTextWidth;

	const std::shared_ptr<Font> titleFont = UiMetrics::inPixels(Font::boldOf(bodyFont->getPath()), bodyFont->getSize());

	mLines[0] = new TextComponent(mWindow, "", titleFont, theme->TextSmall.color, ALIGN_LEFT);
	mLines[1] = new TextComponent(mWindow, "", bodyFont, theme->Text.color, ALIGN_LEFT);
	mLines[2] = actionLine ? new TextComponent(mWindow, "", bodyFont, theme->Text.color, ALIGN_LEFT) : nullptr;

	mIcon = new TextComponent(mWindow, "", Font::get((int)(Renderer::getScreenHeight() * 0.045f * UiMetrics::scale())), theme->TextSmall.color, ALIGN_CENTER);
	mImage = nullptr;

	mIcon->setExtraType(ExtraType::EXTRACHILDREN);
	addChild(mIcon);

	for (auto line : mLines)
		if (line != nullptr)
		{
			line->setExtraType(ExtraType::EXTRACHILDREN);
			addChild(line);
		}

	layout();
	setOpacity(OPACITY);

	// (the texts that scroll only move while they are shown)
	onShow();
}

AsyncNotificationComponent::~AsyncNotificationComponent()
{
	// children flagged as extra are deleted by GuiComponent
}

void AsyncNotificationComponent::close()
{
	mClosing = true;
	mFadeTime = -1;
	clearTask(); // (here: the fade does not run behind another app)
}

void AsyncNotificationComponent::clearTask()
{
#ifdef __ANDROID__
	if (mTaskId != 0)
		AndroidBridge::taskEnd(mTaskId);
#endif
}

void AsyncNotificationComponent::setTask()
{
#ifdef __ANDROID__
	if (mTaskId == 0)
	{
		if (!AndroidBridge::noticesOn())
			return;

		std::unique_lock<std::mutex> lock(mMutex);
		mTaskId = AndroidBridge::newTaskId();
		post();
	}
	mWindow->displayNotificationMessage(_("SEE THE PROGRESS IN THE NOTIFICATIONS"));
#endif
}

// How the task goes, to Android. Called with the lock held.
void AsyncNotificationComponent::post()
{
#ifdef __ANDROID__
	if (mTaskId != 0)
		AndroidBridge::taskProgress(mTaskId, mNextLines[0], mNextLines[1], mPercent);
#endif
}

void AsyncNotificationComponent::report(const std::string& message, bool say)
{
	if (say)
		mWindow->displayNotificationMessage(message);
#ifdef __ANDROID__
	if (mTaskId != 0)
		AndroidBridge::notice(message);
#endif
}

void AsyncNotificationComponent::setToast(int duration)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mDuration = duration;
	mLife = 0;

	mMinTextWidth = mStdTextWidth = Renderer::getScreenWidth() * 0.2f * UiMetrics::scale(); // (of the volume meter)
	mDirty = true;
}

void AsyncNotificationComponent::setMeter(bool meter)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mMeter = meter;
	mDirty = true;
}

void AsyncNotificationComponent::refresh(int duration)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mDuration = duration;
	mLife = 0;
}

void AsyncNotificationComponent::updateText(const std::string text, const std::string action)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mNextLines[1] = text;
	mNextLines[2] = action;
	post();
}

void AsyncNotificationComponent::updatePercent(int percent)
{
	std::unique_lock<std::mutex> lock(mMutex);

	if ((percent >= 0) != (mPercent >= 0))
		mDirty = true;

	mPercent = percent;
	post();
}

void AsyncNotificationComponent::updateTitle(const std::string text)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mNextLines[0] = text;
	post();
}

void AsyncNotificationComponent::setIcon(const std::string& glyph)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mNextIcon = glyph;
}

void AsyncNotificationComponent::setImage(const std::string& path)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mNextImage = path;
}

// Sizes everything to the current content. Called with the lock held (or from the constructor).
void AsyncNotificationComponent::layout()
{
	auto theme = ThemeData::getMenuTheme();

	const float screenW = Renderer::getScreenWidth();
	const float screenH = Renderer::getScreenHeight();
	const float pad = PADDING_PX;
	const bool centered = isCentered();
	if (centered)
	{
		mLines[1]->setFont(mLines[0]->getFont());
		mIcon->setFont(mLines[0]->getFont());
	}
	const float maxText = screenW * (centered ? 0.66f : std::min(0.3f * UiMetrics::scale(), 0.5f));

	// image, when there is a valid one, takes the place of the icon
	if (mImage == nullptr && !mShownImage.empty())
	{
		mImage = new ImageComponent(mWindow);
		addChild(mImage);
	}

	bool hasImage = mImage != nullptr && !mShownImage.empty();
	if (mImage != nullptr)
	{
		if (hasImage)
		{
			mImage->setImage(mShownImage);

			// the controller icon is a white shape: it takes the color of the icons
			if (mShownImage.compare(0, 2, ":/") == 0)
				mImage->setColorShift(theme->TextSmall.color);
		}
		mImage->setVisible(hasImage);
	}

	const bool hasIcon = !hasImage && !mIcon->getValue().empty();
	mIcon->setVisible(hasIcon);

	float lineH = mLines[1]->getFont()->getHeight();

	float textW = 0;
	float textH = 0;
	float valueW = 0;
	Vector2f fitted[LINES];
	for (auto line : mLines)
	{
		if (line == nullptr || line->getValue().empty() || (centered && line != mLines[1]) || (mMeter && line != mLines[1]))
			continue;

		// (sized by hand: a text that has not changed is not measured again by the line)
		Vector2f natural = line->getFont()->sizeText(line->getValue(), 1.5f);
		natural[0] = std::min(natural.x(), maxText);
		fitted[line == mLines[0] ? 0 : line == mLines[1] ? 1 : 2] = natural;

		textW = std::max(textW, natural.x());
		textH += natural.y();
	}

	valueW = textW;
	textW = mMeter ? mStdTextWidth : centered ? textW : std::max(textW, mMinTextWidth);

	mBarH = mPercent >= 0 ? std::max(2.0f, lineH * 0.25f) : 0;
	if (mMeter)
		textH = std::max(textH, lineH); // the bar goes beside the value
	else if (mPercent >= 0)
		textH += mBarH + lineH * 0.15f;

	float iconW = 0;
	float iconH = 0;
	if (hasImage)
	{
		// a vector icon of the app is as big as the icon glyphs
		const bool isGlyph = mShownImage.compare(0, 2, ":/") == 0;
		iconW = iconH = isGlyph ? mIcon->getFont()->getHeight() * 1.1f : std::max(screenH * 0.08f * UiMetrics::scale(), lineH * 2.5f);
		mImage->setMaxSize(iconW, iconH);
	}
	else if (hasIcon)
	{
		mIcon->setSize(0, 0);
		mIcon->setText(mIcon->getValue());
		iconW = centered ? mIcon->getSize().x() : std::max(mIcon->getSize().x(), mIcon->getFont()->getHeight() * 1.05f);
		iconH = mIcon->getSize().y();
	}

	const float gap = (iconW > 0) ? pad : 0;
	const float contentH = std::max(textH, iconH);

	Vector2f fullSize(2 * pad + iconW + gap + textW, 2 * pad + contentH);
	setSize(fullSize);
	mFullSize = fullSize;

	// (once the toast has its size, which sets again the size of the lines inside)
	mReadTime = 0;
	for (int i = 0; i < LINES; i++)
		if (mLines[i] != nullptr && !mLines[i]->getValue().empty() && !(mMeter && i != 1))
		{
			// a long text line stays on one line and scrolls sideways (the title is only cut)
			const float full = mLines[i]->getFont()->sizeText(mLines[i]->getValue(), 1.5f).x();
			mLines[i]->setAutoScroll(i != 0 && full > maxText);

			// the text starts to move 1 second after the toast appears (no more wait than the one of the loop), a bit
			// faster than the ones of the lists, and the toast stays what it takes to read it to the end
			if (i != 0 && full > maxText)
			{
				mLines[i]->setMarquee(0, 1.6f);
				const float textWidth = mLines[i]->getFont()->sizeText(mLines[i]->getValue()).x();
				mReadTime = std::max(mReadTime, 1000 + (int)(textWidth * 1000.0f / mLines[i]->getMarqueeSpeed()));
			}
			mLines[i]->setSize(fitted[i].x(), fitted[i].y());
		}

	if (hasImage)
	{
		mImage->setOrigin(0.5f, 0.5f);
		mImage->setPosition(pad + iconW / 2.0f, fullSize.y() / 2.0f);
	}
	else if (hasIcon)
	{
		mIcon->setSize(iconW, iconH);
		mIcon->setPosition(pad, (fullSize.y() - iconH) / 2.0f);
	}

	const float x = pad + iconW + gap;
	float y = (fullSize.y() - textH) / 2.0f;
	for (auto line : mLines)
	{
		if (line == nullptr || line->getValue().empty() || (centered && line != mLines[1]) || (mMeter && line != mLines[1]))
		{
			if (line != nullptr)
				line->setVisible(false);

			continue;
		}

		line->setVisible(true);
		if (mMeter)
		{
			// the value at the right, centered with the bar
			line->setPosition(x + textW - valueW, (fullSize.y() - line->getSize().y()) / 2.0f);
			continue;
		}

		line->setPosition(x, y);
		y += line->getSize().y();
	}

	if (mMeter)
	{
		mBarX = x;
		mBarW = std::max(0.0f, textW - valueW - pad);
		mBarY = (fullSize.y() - mBarH) / 2.0f;
	}
	else
	{
		mBarX = x;
		mBarY = y + lineH * 0.15f;
		mBarW = textW;
	}

	mDirty = false;
}

void AsyncNotificationComponent::render(const Transform4x4f& parentTrans)
{
	std::unique_lock<std::mutex> lock(mMutex);

	Transform4x4f trans = parentTrans * getTransform();

	// apply what the other threads asked for
	for (int i = 0; i < LINES; i++)
		if (mLines[i] != nullptr && mNextLines[i] != mLines[i]->getValue())
		{
			mLines[i]->setText(mNextLines[i]);
			mDirty = true;
		}

	if (mNextIcon != mIcon->getValue())
	{
		mIcon->setText(mNextIcon);
		mDirty = true;
	}

	if (mNextImage != mShownImage && (mNextImage.empty() || ResourceManager::getInstance()->fileExists(mNextImage) || Utils::FileSystem::exists(mNextImage)))
	{
		mShownImage = mNextImage;
		mDirty = true;
	}

	if (mDirty)
		layout();

	// a step over the color of the menus, and with an edge, to be told apart from whatever is behind, a menu too
	{
		const auto theme = ThemeData::getMenuTheme();
		const unsigned char opacity = getOpacity();
		Renderer::setMatrix(trans);
		Renderer::drawSolidRectangle(0, 0, mSize.x(), mSize.y(), (theme->getSteppedPageColor(0.1f) & 0xFFFFFF00) | opacity,
			(theme->Text.color & 0xFFFFFF00) | (opacity / 5), std::max(1.0f, std::round(UiMetrics::unit() / 540.0f)), UiMetrics::radius());
	}

	if (mImage != nullptr && mImage->isVisible())
		mImage->render(trans);

	if (mIcon->isVisible())
		mIcon->render(trans);

	for (auto line : mLines)
		if (line != nullptr && line->isVisible())
			line->render(trans);

	if (mPercent >= 0)
	{
		auto theme = ThemeData::getMenuTheme();
		const unsigned char opacity = getOpacity();

		const float percent = std::min(std::max(mPercent / 100.0f, 0.0f), 1.0f);
		const unsigned int track = (theme->Text.color & 0xFFFFFF00) | (unsigned char)((theme->Text.color & 0xFF) * (opacity / 255.0f) * 0.3f);
		const unsigned int fill = (theme->Text.color & 0xFFFFFF00) | (unsigned char)((theme->Text.color & 0xFF) * (opacity / 255.0f));

		Renderer::setMatrix(trans);
		Renderer::drawRect(mBarX, mBarY, mBarW, mBarH, track);
		Renderer::drawRect(mBarX, mBarY, mBarW * percent, mBarH, fill);
	}
}

void AsyncNotificationComponent::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	if (mDuration > 0 && !mClosing)
	{
		mLife += deltaTime;
		// (a text that scrolls is read to the end, and then there are 3 seconds more)
		if (mLife >= std::max(mDuration, mReadTime > 0 ? mReadTime + 3000 : 0))
			close();
	}

	// compute fade effects

	if (mClosing && mFadeTime == -1)
	{
		mFadeOutOpacity = getOpacity();
		mFadeTime = 0;
		return;
	}
	else if (mFadeTime < 500000)
		mFadeTime += deltaTime;

	int alpha = isCentered() ? 255 : OPACITY; // (the messages come over the titles)
	int duration = 400;

	if (mClosing)
	{
		if (mFadeTime <= duration)
		{
			alpha = ((duration - mFadeTime) * 255 / duration);
			mFadeOut = (float)(255 - alpha) / 255.0;
			alpha = (alpha * mFadeOutOpacity) / 255;
		}
		else
		{
			mRunning = false;
			mFadeOut = 0;
		}
	}
	else
	{
		if (mFadeTime <= duration)
		{
			int dt = ((duration - mFadeTime) * 255 / duration);
			mFadeOut = (float)(255 - dt) / 255.0;
			alpha = (mFadeTime * alpha / duration);
		}
		else
			mFadeOut = 0;
	}

	setOpacity((unsigned char)std::max(0, std::min(255, alpha)));
}
