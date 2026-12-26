#pragma once
#ifndef ES_APP_COMPONENTS_ACHIEVEMENT_ROW_H
#define ES_APP_COMPONENTS_ACHIEVEMENT_ROW_H

#include "components/CarouselComponent.h"
#include "components/ComponentGrid.h"
#include "components/TextComponent.h"
#include "components/WebImageComponent.h"

#include <memory>
#include <string>

// A row of the lists of RetroAchievements (the games of the account, the achievements of a game): its badge, its name with something
// faint after it, what it is about under them, and at the end what each list wants
class AchievementRow : public ComponentGrid
{
public:
	AchievementRow(Window* window, const std::string& badge, const std::string& name, const std::string& description, const std::string& tag = "", bool dimmed = false);

	// A component as tall as the row, or a text at the level of each of the others (the second one can have a color of its own)
	void setRight(const std::shared_ptr<GuiComponent>& component);
	void setRight(const std::string& text, const std::string& small, unsigned int smallColor = 0);

	void render(const Transform4x4f& parentTrans) override;
	void onFocusGained() override;
	void onFocusLost() override;
	void setColor(unsigned int color) override;

private:
	std::string mBadge; // until it is seen: there can be hundreds, and each one is a download
	const bool mDimmed;
	bool mSelected = false;
	unsigned int mSmallColor = 0;

	std::shared_ptr<WebImageComponent> mImage;
	std::shared_ptr<CarouselItemTemplate> mName;
	std::shared_ptr<TextComponent> mDescription;
	std::shared_ptr<GuiComponent> mRight;
	std::shared_ptr<TextComponent> mRightSmall;
};

#endif // ES_APP_COMPONENTS_ACHIEVEMENT_ROW_H
