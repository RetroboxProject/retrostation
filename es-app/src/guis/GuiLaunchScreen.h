#pragma once
#ifndef ES_APP_GUIS_GUI_LAUNCH_SCREEN_H
#define ES_APP_GUIS_GUI_LAUNCH_SCREEN_H

#include "components/NinePatchComponent.h"
#include "components/TextComponent.h"
#include "renderers/Renderer.h"
#include "utils/StringUtil.h"
#include "FileData.h"
#include "GuiComponent.h"
#include "LocaleES.h"
#include "SystemData.h"
#include "ThemeData.h"
#include "WindowFocus.h"
#include <algorithm>
#include <memory>

// The popup shown while a game starts, after ES-DE's launch screen: the name of the game
// and of its system, centered over the (dimmed) game list. There is no zoom into the game
// art and no fade to black: the popup stays until the emulator takes the focus, and it is
// closed right then (see WindowFocus).
class GuiLaunchScreen : public GuiComponent
{
public:
	// animate: opens exactly like the Start menu (see GuiMenu): it fades and scales in while moving to its place
	GuiLaunchScreen(Window* window, FileData* game, bool animate = false)
		: GuiLaunchScreen(window, _("LAUNCHING GAME"), game->getName(), game->getSourceFileData()->getSystem()->getFullName(), animate)
	{
	}

	// The same popup with another title and texts, as for a game that is being closed
	GuiLaunchScreen(Window* window, const std::string& title, const std::string& gameName, const std::string& systemFullName, bool animate = false)
		: GuiComponent(window), mBackground(window, ":/frame.png")
	{
		auto theme = ThemeData::getMenuTheme();

		mBackground.setImagePath(theme->Background.path);
		mBackground.setEdgeColor(theme->Background.color);
		mBackground.setCenterColor(theme->Background.centerColor);
		mBackground.setCornerSize(theme->Background.cornerSize);
		mBackground.setPostProcessShader(theme->Background.menuShader);

		const std::string name = Utils::String::toUpper(gameName);
		const std::string systemName = Utils::String::toUpper(systemFullName);

		mTitle = std::make_shared<TextComponent>(window, Utils::String::toUpper(title), Font::get(FONT_SIZE_SMALL), theme->Text.color, ALIGN_CENTER);
		mName = std::make_shared<TextComponent>(window, name, Font::get(FONT_SIZE_LARGE), theme->Text.color, ALIGN_CENTER);
		mSystem = std::make_shared<TextComponent>(window, systemName, theme->Text.font, theme->Text.color, ALIGN_CENTER);

		const float screenWidth = (float)Renderer::getScreenWidth();
		const float screenHeight = (float)Renderer::getScreenHeight();
		const float width = screenWidth * (Renderer::isVerticalScreen() ? 0.80f : 0.55f);
		const float padding = std::min(screenWidth, screenHeight) * 0.04f;

		// the rows are stacked, and each one wraps when its text is wider than the popup
		float y = padding;
		auto addRow = [&](const std::shared_ptr<TextComponent>& text, float gap)
		{
			text->setSize(width - 2 * padding, 0);
			text->setPosition(padding, y);
			y += text->getSize().y() + gap;
		};

		addRow(mTitle, padding * 0.5f);
		addRow(mName, padding * 0.25f);
		addRow(mSystem, padding);

		setSize(width, y);
		const Vector2f target((screenWidth - width) / 2.0f, (screenHeight - y) / 2.0f);
		if (animate)
			animateTo(target);
		else
			setPosition(target.x(), target.y());

		addChild(&mBackground);
		addChild(mTitle.get());
		addChild(mName.get());
		addChild(mSystem.get());

		// WindowFocus closes the popup by itself as soon as the window loses the focus
		WindowFocus::setLaunchScreen([this] { delete this; });
	}

	~GuiLaunchScreen() override
	{
		WindowFocus::setLaunchScreen(nullptr);
	}

	// Home mode: the popup closes by itself after this long, in case the game's window never takes
	// the focus (0: it stays until it does)
	void setAutoClose(int milliseconds)
	{
		mAutoCloseMs = milliseconds;
	}

	void update(int deltaTime) override
	{
		GuiComponent::update(deltaTime);

		if (mAutoCloseMs <= 0 || mAutoCloseRequested)
			return;

		mElapsedMs += deltaTime;
		if (mElapsedMs >= mAutoCloseMs)
		{
			// not from here: the window is going through its stack
			mAutoCloseRequested = true;
			mWindow->postToUiThread([] { WindowFocus::closeLaunchScreen(); });
		}
	}

	// Closes the popup, if it is up
	static void close()
	{
		WindowFocus::closeLaunchScreen();
	}

	void onSizeChanged() override
	{
		GuiComponent::onSizeChanged();
		mBackground.fitTo(mSize, Vector3f::Zero(), Vector2f(-32, -32));
	}

private:
	int mAutoCloseMs = 0;
	int mElapsedMs = 0;
	bool mAutoCloseRequested = false;

	NinePatchComponent mBackground;
	std::shared_ptr<TextComponent> mTitle;
	std::shared_ptr<TextComponent> mName;
	std::shared_ptr<TextComponent> mSystem;
};

#endif // ES_APP_GUIS_GUI_LAUNCH_SCREEN_H
