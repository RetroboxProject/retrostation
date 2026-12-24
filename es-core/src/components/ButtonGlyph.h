#pragma once
#ifndef ES_CORE_COMPONENTS_BUTTON_GLYPH_H
#define ES_CORE_COMPONENTS_BUTTON_GLYPH_H

#include "HelpStyle.h"
#include "components/ImageComponent.h"

#include <string>
#include <utility>
#include <vector>

// The picture of a button of the controller, wherever one is drawn: the one of the set that is chosen (the setting "ButtonGlyphs")
// or, when the theme decides, the one of the theme and, without one, where the button is.
//
// A glyph is the name of a file of resources/help (its whole path is that one, whatever is chosen). A set is a folder in it with the ones that are its own; for the others, a set in
// color ("snes_color") has the ones of the same set in one color, and those the common ones (tools/make_button_glyphs.py).
class ButtonGlyph : public ImageComponent
{
public:
	// The widest of them, for the height: what leaves room for any
	static constexpr float WIDEST = 2.1f;

	// "color" is for the ones that do not have their own. "style" has the ones of the theme (the one of the screens that are not the
	// library, if it is not said)
	ButtonGlyph(Window* window, const std::string& glyph, float height, unsigned int color, const HelpStyle* style = nullptr);

	// The one of a button as the help calls it ("a", "up/down"), "" for the ones it does not have
	static std::string ofButton(const std::string& button);

	// The name and the value of each set
	static std::vector<std::pair<std::string, std::string>> sets();

	void setColor(unsigned int color) override;
	void render(const Transform4x4f& parentTrans) override;

private:
	std::string find(const std::string& glyph, const HelpStyle& style);

	bool mColored = false; // it has its own colors
};

#endif // ES_CORE_COMPONENTS_BUTTON_GLYPH_H
