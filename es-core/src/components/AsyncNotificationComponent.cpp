#include "AsyncNotificationComponent.h"
#include "ThemeData.h"
#include "components/ImageComponent.h"
#include "components/NinePatchComponent.h"
#include "components/TextComponent.h"
#include "LocaleES.h"
#include "Window.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"
#include <algorithm>
#include <cmath>

#define PADDING_PX  (Renderer::getScreenWidth()*0.01)

namespace
{
	// A font of this path and size in pixels (the sizes of the fonts are scaled when they are made)
	std::shared_ptr<Font> fontOf(const std::string& path, int pixels)
	{
		const float scale = std::max(0.01f, Renderer::ScreenSettings::fontScale());
		return Font::get((int)std::ceil(pixels / scale), path);
	}

	// The font, or the same one at the least size in pixels
	std::shared_ptr<Font> atLeast(const std::shared_ptr<Font>& font, int pixels)
	{
		return font->getSize() >= pixels ? font : fontOf(font->getPath(), pixels);
	}
}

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

	// the text is never smaller than the one of the clock, whatever the theme says; on screens under 1080 lines
	// that least size shrinks with them (to 0.7 at 756 lines or less), or the notifications are too big for the screen
	const float shrink = std::min(1.0f, std::max(0.7f, (float)Renderer::getScreenHeight() / 1080.0f));
	const std::shared_ptr<Font> minimumFont = atLeast(theme->TextSmall.font, (int)(window->getClockFontSize() * shrink));
	const std::shared_ptr<Font> bodyFont = minimumFont->getSize() > theme->Text.font->getSize() ? theme->Text.font : minimumFont;

	// Note : Don't localize this text -> It is only used to guess width calculation for the component.
	mMinTextWidth = bodyFont->sizeText("TEXT FOR SIZE CALCULATION TEST").x();
	mStdTextWidth = mMinTextWidth;

	// the title is bold: the bold of the same font when it has one, else Noto Sans Bold, else the normal font
	std::shared_ptr<Font> titleFont = bodyFont;
	{
		std::string path = bodyFont->getPath();
		std::string bold;
		const size_t pos = path.find("Regular");
		if (pos != std::string::npos)
		{
			bold = path;
			bold.replace(pos, 7, "Bold");
		}

		if (bold.empty() || !ResourceManager::getInstance()->fileExists(bold))
			bold = Font::getNotoSansPath(true);

		if (!bold.empty() && ResourceManager::getInstance()->fileExists(bold))
			titleFont = fontOf(bold, bodyFont->getSize());
	}

	mLines[0] = new TextComponent(mWindow, "", titleFont, theme->TextSmall.color, ALIGN_LEFT);
	mLines[1] = new TextComponent(mWindow, "", bodyFont, theme->Text.color, ALIGN_LEFT);
	mLines[2] = actionLine ? new TextComponent(mWindow, "", bodyFont, theme->Text.color, ALIGN_LEFT) : nullptr;

	mIcon = new TextComponent(mWindow, "", Font::get((int)(Renderer::getScreenHeight() * 0.045f)), theme->TextSmall.color, ALIGN_CENTER);
	mImage = nullptr;

	mFrame = new NinePatchComponent(window);
	mFrame->setImagePath(theme->Background.path);
	mFrame->setEdgeColor(theme->Background.color);
	mFrame->setCenterColor(theme->Background.centerColor);
	mFrame->setCornerSize(theme->Background.cornerSize);
	mFrame->setPostProcessShader(theme->Background.menuShader, false);

	mFrame->setExtraType(ExtraType::EXTRACHILDREN);
	mIcon->setExtraType(ExtraType::EXTRACHILDREN);
	addChild(mFrame);
	addChild(mIcon);

	for (auto line : mLines)
		if (line != nullptr)
		{
			line->setExtraType(ExtraType::EXTRACHILDREN);
			addChild(line);
		}

	layout();
	setOpacity(200);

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
}

void AsyncNotificationComponent::setToast(int duration)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mDuration = duration;
	mLife = 0;

	// every toast has at least the same width, which is the one of the volume meter
	mMinTextWidth = mTag == "music" ? 0.0f : Renderer::getScreenWidth() * 0.2f;
	mStdTextWidth = mMinTextWidth;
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
}

void AsyncNotificationComponent::updatePercent(int percent)
{
	std::unique_lock<std::mutex> lock(mMutex);

	if ((percent >= 0) != (mPercent >= 0))
		mDirty = true;

	mPercent = percent;
}

void AsyncNotificationComponent::updateTitle(const std::string text)
{
	std::unique_lock<std::mutex> lock(mMutex);

	mNextLines[0] = text;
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
	const bool musicToast = mTag == "music";
	if (musicToast)
	{
		mLines[1]->setFont(mLines[0]->getFont());
		mIcon->setFont(mLines[0]->getFont());
	}
	const float maxText = musicToast ? screenW * 0.66f : screenW * 0.30f;

	// image, when there is a valid one, takes the place of the icon
	if (mImage == nullptr && !mShownImage.empty())
	{
		mImage = new ImageComponent(mWindow);
		mImage->setExtraType(ExtraType::EXTRACHILDREN);
		addChild(mImage);
	}

	bool hasImage = !musicToast && mImage != nullptr && !mShownImage.empty();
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

	const bool hasIcon = (musicToast || !hasImage) && !mIcon->getValue().empty();
	mIcon->setVisible(hasIcon);

	float lineH = mLines[1]->getFont()->getHeight();

	float textW = 0;
	float textH = 0;
	float valueW = 0;
	Vector2f fitted[LINES];
	for (auto line : mLines)
	{
		if (line == nullptr || line->getValue().empty() || (musicToast && line != mLines[1]) || (mMeter && line != mLines[1]))
			continue;

		// (sized by hand: a text that has not changed is not measured again by the line)
		Vector2f natural = line->getFont()->sizeText(line->getValue(), 1.5f);
		natural[0] = std::min(natural.x(), maxText);
		fitted[line == mLines[0] ? 0 : line == mLines[1] ? 1 : 2] = natural;

		textW = std::max(textW, natural.x());
		textH += natural.y();
	}

	valueW = textW;
	textW = mMeter ? mStdTextWidth : std::max(textW, mMinTextWidth);

	mBarH = mPercent >= 0 ? std::max(2.0f, lineH * 0.25f) : 0;
	if (mMeter)
		textH = std::max(textH, lineH); // the bar goes beside the value
	else if (mPercent >= 0)
		textH += mBarH + lineH * 0.15f;

	float iconW = 0;
	float iconH = 0;
	if (hasImage)
	{
		if (mShownImage.compare(0, 2, ":/") == 0)
		{
			// a vector icon of the app: as big as the icon glyphs
			iconW = iconH = mIcon->getFont()->getHeight() * 1.1f;
			mImage->setSize(iconW, iconH);
		}
		else
		{
			iconW = iconH = std::max(screenH * 0.08f, lineH * 2.5f);
			mImage->setMaxSize(iconW, iconH);
		}
	}
	else if (hasIcon)
	{
		mIcon->setSize(0, 0);
		mIcon->setText(mIcon->getValue());
		iconW = musicToast ? mIcon->getSize().x() : std::max(mIcon->getSize().x(), mIcon->getFont()->getHeight() * 1.05f);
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

	mFrame->fitTo(mSize, Vector3f::Zero(), Vector2f(-32, -32));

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
		if (line == nullptr || line->getValue().empty() || (musicToast && line != mLines[1]) || (mMeter && line != mLines[1]))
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

	mFrame->render(trans);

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

	int alpha = 200;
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
