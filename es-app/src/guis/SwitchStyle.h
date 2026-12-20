#pragma once
#ifndef ES_APP_GUIS_SWITCH_STYLE_H
#define ES_APP_GUIS_SWITCH_STYLE_H

#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "HelpPrompt.h"
#include "math/Transform4x4f.h"
#include <memory>
#include <string>
#include <vector>

class Window;

// What the pages of the menus like the Switch's have in common: the panel of the theme's menu color, a title over a separator,
// and the help of the buttons under another one, to the right, with the sizes of the overlay of Retrobox. The metrics
// are in pixels, and the lists of the pages go between `top` and `bottom`.
class SwitchStyle
{
public:
	explicit SwitchStyle(Window* window);

	void setTitle(const std::string& title);

	// The panel, the title and its separator
	void renderFrame(const Transform4x4f& trans);

	// The separator of the help and the prompts, right-aligned
	void renderHelp(const Transform4x4f& trans, const std::vector<HelpPrompt>& prompts);

	float margin, headerH, top, bottom, rowH, line, border, helpTop, helpH;

private:
	Window* mWindow;
	std::string mTitleText;
	std::shared_ptr<TextComponent> mTitle;

	struct HelpItem
	{
		std::shared_ptr<ImageComponent> glyph;
		std::shared_ptr<TextComponent> text;
		float width;
	};

	std::vector<HelpItem> mHelp;
	std::string mHelpKey;
};

#endif
