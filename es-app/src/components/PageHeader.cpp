#include "components/PageHeader.h"

#include "LocaleES.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "Window.h"
#include "components/RoundButton.h"
#include "renderers/Renderer.h"
#include "views/MainTabs.h"

// (the texts stop before the right end, where Android's bar has the controllers under it)
static const float END = 0.9f;

PageHeader::PageHeader(Window* window, const std::string& title, const std::function<void()>& back)
	: GuiComponent(window), mTitle(window), mDetail(window), mBand(UiMetrics::pageTop())
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	mTitle.setFont(UiMetrics::titleFont());
	mTitle.setVerticalAlignment(ALIGN_CENTER);
	mTitle.setText(title);
	addChild(&mTitle);
	setBack(back);

	mDetail.setFont(UiMetrics::titleFont(0.6f));
	mDetail.setColor(faintText(0xA8));
	mDetail.setVerticalAlignment(ALIGN_CENTER);
	addChild(&mDetail);
}

PageHeader::~PageHeader()
{
}

void PageHeader::setTitle(const std::string& title)
{
	mTitle.setText(title);
	layoutTitle();
}

void PageHeader::setBack(const std::function<void()>& back)
{
	mBack = back != nullptr ? makeButton(":/icons/arrow-left-line.svg", back, UiMetrics::pageMargin()) : nullptr;
	layoutTitle();
}

void PageHeader::layoutTitle()
{
	const float left = UiMetrics::titleLeft(mBack != nullptr);
	const float width = std::min(std::ceil(mTitle.getFont()->sizeText(mTitle.getText()).x()) + 1.0f, end() - left);
	mTitle.setPosition(EsLocale::isRTL() ? mSize.x() - UiMetrics::pageMargin() - width : left, UiMetrics::titleTop());
	mTitle.setSize(width, UiMetrics::titleHeight());
	mTitle.scrollIfLong();
}

std::unique_ptr<RoundButton> PageHeader::makeButton(const std::string& icon, const std::function<void()>& action, float x)
{
	const float side = UiMetrics::backButtonSide();
	auto button = std::unique_ptr<RoundButton>(new RoundButton(mWindow, icon, action));
	button->setPosition(x, std::round(UiMetrics::titleTop() + (UiMetrics::titleHeight() - side) / 2.0f));
	button->setSize(side, side);
	addChild(button.get());
	return button;
}

void PageHeader::setAction(const std::string& icon, const std::function<void()>& action)
{
	const float edge = Renderer::getTopInset() > 0 ? end() : mSize.x() - UiMetrics::pageMargin(); // (see END)
	mAction = makeButton(icon, action, std::round(edge - UiMetrics::backButtonSide()));
}

float PageHeader::end() const
{
	return mAction != nullptr ? mAction->getPosition().x() - UiMetrics::titleHeight() * 0.3f : END * mSize.x();
}

void PageHeader::setDetail(const std::string& detail)
{
	mDetail.setPosition(right(), UiMetrics::titleTop());
	mDetail.setSize(end() - right(), UiMetrics::titleHeight());
	mDetail.setText(detail);
	mDetail.scrollIfLong();
}

float PageHeader::right() const
{
	return mTitle.getPosition().x() + mTitle.getSize().x() + UiMetrics::titleHeight() * 0.6f;
}

void PageHeader::render(const Transform4x4f& parentTrans)
{
	mTitle.setColor(ThemeData::getMenuTheme()->Title.color); // (the theme may change with the page open: its options are in one)

	// the panel, with the title and the help over darker bands (see renderEdges)
	const auto theme = ThemeData::getMenuTheme();
	const float width = mSize.x(), bottom = UiMetrics::pageBottom();
	const unsigned int edge = theme->getPageEdgeColor();

	Renderer::setMatrix(parentTrans * getTransform());
	const unsigned int band = mOverPicture ? (edge & 0xFFFFFF00) | 0xD0 : edge;
	Renderer::drawRect(0.0f, 0.0f, width, mBand, band);
	if (!mOverPicture)
		Renderer::drawRect(0.0f, mBand, width, bottom - mBand, theme->getPageColor());
	Renderer::drawRect(0.0f, bottom, width, mSize.y() - bottom, band);

	GuiComponent::render(parentTrans);

	// (as the pages of the menus: the help is under what is pushed over the main view)
	if (mWindow->peekGui() == getParent())
		mWindow->renderHelpPromptsEarly(parentTrans);
}

void PageHeader::renderEdges(const Transform4x4f& parentTrans)
{
	const auto theme = ThemeData::getMenuTheme();
	const float line = std::max(1.0f, std::round(UiMetrics::unit() / 540.0f));
	const unsigned int color = Renderer::mixColors(theme->getPageEdgeColor() | 0xFF, theme->Text.color | 0xFF, theme->isLight() ? 0.12f : 0.25f); // (dark over light is seen more)

	Renderer::setMatrix(parentTrans * getTransform());
	Renderer::drawRect(0.0f, mBand, mSize.x(), line, color);
	Renderer::drawRect(0.0f, UiMetrics::pageBottom(), mSize.x(), line, color);
}
