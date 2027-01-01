#include "components/PictureRow.h"

#include "ThemeData.h"
#include "UiMetrics.h"
#include "renderers/Renderer.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <map>

static const char* const NAME = R"=====(
<stackpanel size="1">
	<separator>8</separator>
	<text multiline="false" linespacing="1" verticalAlignment="center" size="0 1">
		<text>${name}</text>
		<fontPath>${menu.text.font.path}</fontPath>
		<fontSize>${textSize}</fontSize>
		<color>${menu.text.color}</color>
		<opacity>${activeOpacity}</opacity>
		<storyboard event="activate">
			<animation property="color" to="${menu.text.selectedcolor}"/>
		</storyboard>
		<storyboard event="deactivate">
			<animation property="color" to="${menu.text.color}"/>
		</storyboard>
	</text>
	<text multiline="false" linespacing="1" verticalAlignment="center" size="0 1">
		<text>${tag}</text>
		<fontPath>${menu.textsmall.font.path}</fontPath>
		<fontSize>${smallSize}</fontSize>
		<color>${menu.text.color}</color>
		<opacity>${extraOpacity}</opacity>
		<padding>0 2 0 0</padding>
		<storyboard event="activate">
			<animation property="color" to="${menu.text.selectedcolor}"/>
		</storyboard>
		<storyboard event="deactivate">
			<animation property="color" to="${menu.text.color}"/>
		</storyboard>
	</text>
</stackpanel>
)=====";

PictureRow::PictureRow(Window* window, const std::string& picture, const std::string& name, const std::string& description, const std::string& tag, bool dimmed,
	const std::vector<std::string>& badges)
	: ComponentGrid(window, Vector2i(badges.empty() ? 4 : 5, 4)), mPicture(picture.empty() ? ":/cartridge.svg" : picture), mIsIcon(Utils::String::startsWith(picture, ":/icons/")), mDimmed(dimmed)
{
	auto theme = ThemeData::getMenuTheme();

	// the texts are never smaller than the overlay's (the fonts of the menus can be small on a small screen)
	auto textFont = UiMetrics::atLeast(theme->Text.font, UiMetrics::medium());
	auto smallFont = UiMetrics::atLeast(theme->TextSmall.font, UiMetrics::small());

	std::map<std::string, std::string> variables;
	variables["name"] = name;
	variables["tag"] = tag;
	variables["activeOpacity"] = dimmed ? "0.6" : "1";
	variables["extraOpacity"] = dimmed ? "0.3" : "0.7";
	variables["textSize"] = std::to_string(UiMetrics::asFraction((float)textFont->getSize()));
	variables["smallSize"] = std::to_string(UiMetrics::asFraction((float)smallFont->getSize()));

	mName = std::make_shared<CarouselItemTemplate>("template", mWindow);
	mName->loadFromString(NAME, &variables);
	mName->updateBindings(nullptr);

	mImage = std::make_shared<WebImageComponent>(mWindow);
	mDescription = std::make_shared<TextComponent>(mWindow, description, smallFont, theme->Text.color);
	mDescription->setOpacity(dimmed ? 120 : 192);

	const int extra = badges.empty() ? 0 : 1; // the column of the icons, before the one of the name
	setEntry(mImage, Vector2i(0, 0), false, false, Vector2i(1, 4));
	setEntry(mName, Vector2i(2 + extra, 1), false, true);
	setEntry(mDescription, Vector2i(2, 2), false, true, Vector2i(1 + extra, 1));

	const float gap = Renderer::getScreenHeight() * 10.0f / 720.0f;
	const float nameH = textFont->getHeight(), descriptionH = mDescription->getSize().y();
	const float height = std::max(Renderer::getScreenHeight() * 48.0f / 720.0f + gap, nameH + descriptionH);
	const float padding = (height - nameH - descriptionH) / 2.0f / height;

	setRowHeightPerc(0, padding);
	setRowHeightPerc(1, nameH / height);
	setRowHeightPerc(2, descriptionH / height);
	setRowHeightPerc(3, padding);

	const float width = Renderer::getScreenWidth() - 2.0f * UiMetrics::pageMargin();
	setColWidthPerc(0, (height - gap) / width);
	setColWidthPerc(1, gap / width);
	setColWidthPerc(3 + extra, 0.25f);

	if (!badges.empty())
	{
		const float side = std::round(nameH * 0.7f), step = side + gap * 0.6f;
		mBadges = std::make_shared<GuiComponent>(mWindow);
		mBadges->setSize(step * badges.size(), nameH);

		for (size_t i = 0; i < badges.size(); i++)
		{
			auto badge = std::make_shared<ImageComponent>(mWindow);
			badge->setImage(badges[i]);
			badge->setMaxSize(side, side);
			badge->setOrigin(0.0f, 0.5f);
			badge->setPosition(step * i, nameH / 2.0f);
			badge->setColorShift(theme->Text.color);
			mBadgeImages.push_back(badge);
			mBadges->addChild(badge.get());
		}

		setColWidthPerc(2, mBadges->getSize().x() / width);
		setEntry(mBadges, Vector2i(2, 1), false, false);
	}

	mImage->setMaxSize(height - gap, height - gap);
	if (dimmed)
	{
		mImage->setColorShift(0x80808080);
		mImage->setOpacity(120);
	}

	setSize(0, height);
}

void PictureRow::setRight(const std::shared_ptr<GuiComponent>& component)
{
	mRight = component;
	if (mDimmed)
		mRight->setOpacity(120);
	setEntry(mRight, Vector2i(getGridSize().x() - 1, 0), false, true, Vector2i(1, 4));
}

void PictureRow::setRight(const std::string& text, const std::string& small, unsigned int smallColor)
{
	const unsigned int color = ThemeData::getMenuTheme()->Text.color;
	auto right = std::make_shared<TextComponent>(mWindow, text, UiMetrics::atLeast(ThemeData::getMenuTheme()->Text.font, UiMetrics::medium()), color, ALIGN_RIGHT);
	right->setOpacity(mDimmed ? 120 : 255);
	mRight = right;
	mRightSmall = std::make_shared<TextComponent>(mWindow, small, mDescription->getFont(), color, ALIGN_RIGHT);
	mSmallColor = smallColor;
	setEntry(mRight, Vector2i(getGridSize().x() - 1, 1), false, true);
	setEntry(mRightSmall, Vector2i(getGridSize().x() - 1, 2), false, true);
}

void PictureRow::render(const Transform4x4f& parentTrans)
{
	if (!mPicture.empty() && Renderer::isVisibleOnScreen(Renderer::getScreenRect(parentTrans * getTransform(), mSize)))
	{
		mImage->setImage(mPicture);
		mPicture.clear();
	}

	ComponentGrid::render(parentTrans);
}

void PictureRow::onFocusGained()
{
	if (!mSelected)
		mName->playDefaultActivationStoryboard(true);
	mSelected = true;
}

void PictureRow::onFocusLost()
{
	if (mSelected)
		mName->playDefaultActivationStoryboard(false);
	mSelected = false;
}

void PictureRow::setColor(unsigned int color)
{
	mDescription->setColor(color);
	for (auto& badge : mBadgeImages)
		badge->setColorShift(color);
	if (mIsIcon)
		mImage->setColorShift(color);
	if (mRight != nullptr)
		mRight->setColor(color);
	if (mRightSmall != nullptr)
		mRightSmall->setColor(mSmallColor != 0 && !mSelected ? mSmallColor : color);
}
