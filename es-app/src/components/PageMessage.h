#pragma once
#ifndef ES_APP_COMPONENTS_PAGE_MESSAGE_H
#define ES_APP_COMPONENTS_PAGE_MESSAGE_H

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"

#include <string>

// What a page says when that is all that it has: a picture, a message and, smaller, what to do about it, in the middle of the screen
class PageMessage : public GuiComponent
{
public:
	PageMessage(Window* window, const std::string& icon, const std::string& text);

	void setHint(const std::string& hint);

	// Where what is below all of it can begin
	float bottom() const { return mHint.getPosition().y() + mHint.getSize().y(); }

private:
	ImageComponent mIcon;
	TextComponent mText;
	TextComponent mHint;
};

#endif // ES_APP_COMPONENTS_PAGE_MESSAGE_H
