#pragma once
#ifndef ES_APP_COMPONENTS_PICTURE_ROW_H
#define ES_APP_COMPONENTS_PICTURE_ROW_H

#include "components/CarouselComponent.h"
#include "components/ComponentGrid.h"
#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "components/WebImageComponent.h"

#include <memory>
#include <string>
#include <vector>

// A row of the lists of things that have a picture (the apps, the games of RetroAchievements, the achievements of a game): the
// picture, its name with something faint after it (and icons before it, if any), what it is about under them, and at the
// end what each list wants
class PictureRow : public ComponentGrid
{
public:
	PictureRow(Window* window, const std::string& picture, const std::string& name, const std::string& description, const std::string& tag = "", bool dimmed = false,
		const std::vector<std::string>& badges = {});

	// A component as tall as the row, or a text at the level of each of the others (the second one can have a color of its own)
	void setRight(const std::shared_ptr<GuiComponent>& component);
	void setRight(const std::string& text, const std::string& small, unsigned int smallColor = 0);

	void render(const Transform4x4f& parentTrans) override;
	void onFocusGained() override;
	void onFocusLost() override;
	void setColor(unsigned int color) override;

private:
	std::string mPicture; // until it is seen: there can be hundreds, and some are a download
	const bool mIsIcon; // one of the frontend's: it has the color of the text
	const bool mDimmed;
	bool mSelected = false;
	unsigned int mSmallColor = 0;

	std::shared_ptr<WebImageComponent> mImage;
	std::shared_ptr<CarouselItemTemplate> mName;
	std::shared_ptr<TextComponent> mDescription;
	std::shared_ptr<GuiComponent> mRight;
	std::shared_ptr<TextComponent> mRightSmall;
	std::shared_ptr<GuiComponent> mBadges; // the icons before the name, in a column of their own
	std::vector<std::shared_ptr<ImageComponent>> mBadgeImages;
};

#endif // ES_APP_COMPONENTS_PICTURE_ROW_H
