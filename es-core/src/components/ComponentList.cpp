#include "Sound.h"
#include "components/ComponentList.h"
#include "LocaleES.h"
#include "TextToSpeech.h"

#include "components/TextComponent.h"
#include "components/SwitchComponent.h"
#include "components/SliderComponent.h"
#include "components/OptionListComponent.h"

static const int HOLD_TIME = 500; // ms that a press stays still to be more than a tap

ComponentList::ComponentList(Window* window) : IList<ComponentListRow, std::string>(window, LIST_SCROLL_STYLE_SLOW, LIST_NEVER_LOOP), mScrollbar(window)
{
	mHotRow = -1;
	mPressedRow = -1;
	mPressedPoint = Vector2i(-1, -1);
	mIsDragging = false;

	mSelectorBarOffset = 0;
	mCameraOffset = 0;
	mFocused = false;
	mOldCursor = -1; 
	mReadOnly = false;

	mScrollbar.loadFromMenuTheme();	
}

void ComponentList::addRow(const ComponentListRow& row, bool setCursorHere, bool updateSize, const std::string& userData)
{
	IList<ComponentListRow, std::string>::Entry e;
	e.name = "";
	e.object = userData;
	e.data = row;

	this->add(e);

	ComponentListRow& data = mEntries.back().data;

	for(auto it = data.elements.cbegin(); it != data.elements.cend(); it++)
		addChild(it->component.get());

	if (updateSize)
	{
		updateElementSize(data);
		updateElementPosition(data);
	}

	// Fix group initial cursor position
	if (mCursor == 0 && mEntries.size() == 2 && !mEntries[0].data.selectable)
		setCursorHere = true;

	if(setCursorHere)
	{
		mCursor = (int)mEntries.size() - 1;
		onCursorChanged(CURSOR_STOPPED);
	}
	else if (mFocused && mCursor == 0 && mEntries.size() == 1)
		onCursorChanged(CURSOR_STOPPED);
}

void ComponentList::removeLastRowIfGroup()
{
	int index = mEntries.size() - 1;
	if (index < 0)
		return;

	if (mEntries.at(index).data.group)
		mEntries.erase(mEntries.begin() + index);
}

void ComponentList::addGroup(const std::string& label, bool forceVisible)
{	
	removeLastRowIfGroup(); // (there is nothing in the one before)

	auto theme = ThemeData::getMenuTheme();
	if (!forceVisible && !theme->Group.visible)
		return;

	ComponentListRow row;

	auto group = std::make_shared<TextComponent>(mWindow, label, theme->Group.font, theme->Group.color);

	if (EsLocale::isRTL() && ((Alignment)theme->Group.alignment) == Alignment::ALIGN_LEFT)
		group->setHorizontalAlignment(Alignment::ALIGN_RIGHT);
	else
		group->setHorizontalAlignment((Alignment) theme->Group.alignment);

	group->setLineSpacing(theme->Group.lineSpacing);

	row.addElement(group, true);
	row.selectable = false;
	row.group = true;
	addRow(row);
}

void ComponentList::setRowMetrics(float padding, float minHeight, float bleed)
{
	mRowPadding = padding;
	mMinRowHeight = minHeight;
	mBleed = bleed;
	onSizeChanged();
}

void ComponentList::onSizeChanged()
{
	IList::onSizeChanged();

	float yOffset = 0;
	for(auto it = mEntries.cbegin(); it != mEntries.cend(); it++)
	{
		updateElementSize(it->data);
		updateElementPosition(it->data, yOffset);
		if (it - mEntries.cbegin() == mCursor)
			mSelectorBarOffset = yOffset;
		yOffset += getRowHeight(it->data);
	}

	updateCameraOffset();
}

void ComponentList::onFocusLost()
{
	mFocused = false;

	if (size())
	{
		for (auto it = mEntries.cbegin(); it != mEntries.cend(); it++)
			for (auto elt : it->data.elements)
				elt.component->onFocusLost();
	}
}

void ComponentList::onFocusGained()
{
	mFocused = true;

	if (size())
	{
		for (auto it = mEntries.cbegin(); it != mEntries.cend(); it++)
			for (auto elt : it->data.elements)
				elt.component->onFocusLost();

		for (auto elt : mEntries.at(mCursor).data.elements)
			elt.component->onFocusGained();
	}
}

static GuiComponent* rightmostElement(const ComponentListRow& row)
{
	return (EsLocale::isRTL() ? row.elements.front() : row.elements.back()).component.get();
}

bool ComponentList::accept()
{
	if (mReadOnly || size() == 0)
		return false;

	const auto& row = mEntries.at(mCursor).data;
	if (row.accept)
	{
		const auto accept = row.accept; // (the row may be gone before it ends)
		accept();
		return true;
	}

	return !row.elements.empty() && rightmostElement(row)->accept();
}

bool ComponentList::input(InputConfig* config, Input input)
{
	if (mReadOnly || size() == 0)
		return false;

	auto& row = mEntries.at(mCursor).data;
	if (row.accept && (input.value == 0) == row.acceptOnRelease && config->isMappedTo(BUTTON_OK, input))
		return accept();

	// give it to the current row's input handler
	if (row.input_handler)
	{
		if (row.input_handler(config, input))
			return true;
	}
	// no input handler assigned, do the default, which is to give it to the rightmost element in the row
	else if (!row.accept && !row.elements.empty() && rightmostElement(row)->input(config, input))
		return true;

	// input handler didn't consume the input - try to scroll
	if(config->isMappedLike("up", input))
	{
		return listInput(input.value != 0 ? -1 : 0);
	}else if(config->isMappedLike("down", input))
	{
		return listInput(input.value != 0 ? 1 : 0);

	}else if(config->isMappedTo("pageup", input))
	{
		return listInput(input.value != 0 ? -6 : 0);
	}else if(config->isMappedTo("pagedown", input)){
		return listInput(input.value != 0 ? 6 : 0);
	}

	return false;
}

void ComponentList::update(int deltaTime)
{
	mScrollbar.update(deltaTime);

	listUpdate(deltaTime);

	if (mPressedRow >= 0 && !mSlopPassed && (mPressedTime += deltaTime) >= HOLD_TIME && mEntries.at(mPressedRow).data.held)
	{
		const auto held = mEntries.at(mPressedRow).data.held; // (the row may be gone before it ends)
		mPressedRow = -1;
		mPressedPoint = Vector2i(-1, -1);
		mWindow->releaseMouseCapture();
		held();
		return;
	}

	if(size())
	{
		if (mUpdateType == ComponentListFlags::UpdateType::UPDATE_ALWAYS)
		{
			for (auto& entry : mEntries)
				for (auto it = entry.data.elements.cbegin(); it != entry.data.elements.cend(); it++)
					it->component->update(deltaTime);
		}
		else if (mUpdateType == ComponentListFlags::UpdateType::UPDATE_WHEN_SELECTED)
		{
			// update our currently selected row
			for (auto it = mEntries.at(mCursor).data.elements.cbegin(); it != mEntries.at(mCursor).data.elements.cend(); it++)
				it->component->update(deltaTime);
		}
	}
}

// every step through a menu sounds
void ComponentList::onScroll(int /*amt*/)
{
	Sound::navigation(Sound::Nav::Scroll);
}

void ComponentList::onCursorChanged(const CursorState& state)
{
	mScrollbar.onCursorChanged();

	// update the selector bar position
	// in the future this might be animated
	mSelectorBarOffset = 0;
	for (int i = 0; i < mCursor; i++)
		mSelectorBarOffset += getRowHeight(mEntries.at(i).data);

	updateCameraOffset();

	// this is terribly inefficient but we don't know what we came from so...
	if (mFocused && mCursor >= 0 && mCursor < size())
	{
		for (auto it = mEntries.cbegin(); it != mEntries.cend(); it++)
			for (auto elt : it->data.elements)
				elt.component->onFocusLost();

		for (auto elt : mEntries.at(mCursor).data.elements)
			elt.component->onFocusGained();
	}

	if (mCursorChangedCallback)
		mCursorChangedCallback(state);

	updateHelpPrompts();

	// tts
	if (state == CURSOR_STOPPED && mOldCursor != mCursor)
		saySelectedLine();
}

void ComponentList::saySelectedLine()
{
	if (mReadOnly)
		return;

	int n = 0;

	if (!(mCursor >= 0 && mCursor < mEntries.size())) 
		return;

	mOldCursor = mCursor;
	for (auto& element : mEntries.at(mCursor).data.elements)
	{
		if (element.component->isKindOf<TextComponent>())
		{
			TextToSpeech::getInstance()->say(element.component->getValue(), n > 0);
			n++;
		}
		if (element.component->isKindOf<SliderComponent>())
		{
			SliderComponent* slider = dynamic_cast<SliderComponent*>(element.component.get());
			if (slider == nullptr)
				continue;

			float v = slider->getValue();
			char strval[32];
			snprintf(strval, 32, "%.0f", v);
			TextToSpeech::getInstance()->say(std::string(strval) + _(slider->getSuffix().c_str()), n > 0);
			n++;
		}
		if (element.component->isKindOf<SwitchComponent>())
		{
			TextToSpeech::getInstance()->say(((SwitchComponent*)element.component.get())->getState() ? _("ENABLED") : _("DISABLED"), n > 0);
			n++;
		}
		if (element.component->isKindOf<OptionListComponent<std::string>>())
		{
			OptionListComponent<std::string>* optionList = dynamic_cast<OptionListComponent<std::string>*>(element.component.get());
			if (optionList == nullptr)
				continue;

			if (optionList->IsMultiSelect())
				TextToSpeech::getInstance()->say(Utils::String::join(optionList->getSelectedObjects(), ", "));
			else
				TextToSpeech::getInstance()->say(optionList->getSelectedName(), n > 0);

			n++;
		}
	}
}

void ComponentList::updateCameraOffset()
{
	// move the camera to scroll
	const float totalHeight = getTotalRowHeight();
	if(totalHeight > mSize.y() && mCursor < mEntries.size())
	{
		float target = mSelectorBarOffset + getRowHeight(mEntries.at(mCursor).data)/2 - (mSize.y() / 2);

		// clamp it
		mCameraOffset = 0;
		unsigned int i = 0;
		while(mCameraOffset < target && i < mEntries.size())
		{
			mCameraOffset += getRowHeight(mEntries.at(i).data);
			i++;
		}

		if(mCameraOffset < 0)
			mCameraOffset = 0;
		else if(mCameraOffset + mSize.y() > totalHeight)
			mCameraOffset = totalHeight - mSize.y();
	}
	else
		mCameraOffset = 0;
}

void ComponentList::render(const Transform4x4f& parentTrans)
{
	if (!size())
		return;

	float opacity = getOpacity() / 255.0;
	auto menuTheme = ThemeData::getMenuTheme();
	unsigned int selectorColor = menuTheme->Text.selectorColor;
	unsigned int selectorGradientColor = menuTheme->Text.selectorGradientColor;
	unsigned int selectedColor = menuTheme->Text.selectedColor;
	unsigned int bgColor = menuTheme->Background.color;
	unsigned int separatorColor = menuTheme->Text.separatorColor;
	unsigned int textColor = menuTheme->Text.color;
	bool selectorGradientHorz = menuTheme->Text.selectorGradientType;

	Transform4x4f trans = parentTrans * getTransform();

	// clip everything to be inside our bounds (and what the colors go on for)
	Vector3f dim(mSize.x(), mSize.y(), 0);
	dim = trans * dim - trans.translation();

	Renderer::pushClipRect(trans.translation().x() - mBleed, trans.translation().y(), Math::round(dim.x() + 2 * mBleed), Math::round(dim.y() + 1));

	const auto drawAcross = [this, opacity](float y, float height, unsigned int color, unsigned int colorEnd, bool horizontal = false, float strength = 1.0f)
	{
		const auto faded = [opacity, strength](unsigned int c) { return c & 0xFFFFFF00 | (unsigned char)((c & 0xFF) * opacity * strength); };
		Renderer::drawRect(-mBleed, y, mSize.x() + 2 * mBleed, height, faded(color), faded(colorEnd), horizontal);
	};

	// (a theme that leaves the names of the groups without a background has one here, in the pages and in the windows)
	const bool shadeGroups = (menuTheme->Group.backgroundColor & 0xFF) == 0;
	const unsigned int groupColor = shadeGroups ? menuTheme->getPageGroupColor() : menuTheme->Group.backgroundColor;

	// scroll the camera
	trans.translate(Vector3f(0, -Math::round(mCameraOffset), 0));

	float y = 0;

	std::vector<float> rowHeights(mEntries.size(), -1.0f);
	std::vector<GuiComponent*> drawAfterCursor;

	for (unsigned int i = 0; i < mEntries.size(); i++)
	{
		auto& entry = mEntries.at(i);

		float rowHeight = getRowHeight(entry.data);
		rowHeights[i] = rowHeight;

		if (y - mCameraOffset + rowHeight >= 0)
		{
			if (!mReadOnly && mFocused && entry.data.selectable && i == mCursor)
			{
				Renderer::setMatrix(trans);

				if (selectorColor != bgColor && (selectorColor & 0xFF) != 0)
					drawAcross(mSelectorBarOffset, rowHeight, selectorColor, selectorGradientColor, selectorGradientHorz);
			}

			if (!mReadOnly && i == mHotRow)
			{
				Renderer::setMatrix(trans);
				drawAcross(y, rowHeight, selectorColor, selectorGradientColor, selectorGradientHorz, 0.1f);
			}

			if (entry.data.group && groupColor != 0)
			{
				Renderer::setMatrix(trans);
				drawAcross(y, rowHeight, groupColor, groupColor);
			}

			for (auto& element : entry.data.elements)
			{
				if (element.component->isKindOf<TextComponent>())
				{
					auto text = static_cast<TextComponent*>(element.component.get());
					const bool overflows = text->getFont()->sizeText(text->getValue()).x() > text->getSize().x();
					text->setAutoScroll(overflows && i == mCursor ? TextComponent::AutoScrollType::HORIZONTAL : TextComponent::AutoScrollType::NONE);
				}

				if (!mReadOnly && Settings::DebugMouse() && i == mHotRow)
					element.component->setColor(0xFFFF00FF);
				else 
				if (entry.data.group)
					element.component->setColor(menuTheme->Group.color);
				else
				{
					if (!mReadOnly && entry.data.selectable && mFocused && i == mCursor)
						element.component->setColor(selectedColor);
					else
						element.component->setColor(textColor);
				}
					
				if (element.component->isKindOf<TextComponent>())
					drawAfterCursor.push_back(element.component.get());
				else
					element.component->render(trans);
			}
		}
		
		y += rowHeight;
		if (y - mCameraOffset > mSize.y())
			break;
	}

	for (auto it : drawAfterCursor)
		it->render(trans);

	// draw separators
	if (separatorColor != 0 ||  menuTheme->Group.separatorColor != 0)
	{		
		Renderer::setMatrix(trans);

		bool prevIsGroup = false;

		y = 0;
		for (unsigned int i = 0; i < mEntries.size(); i++)
		{
			auto height = rowHeights[i];
			if (height >= 0)
			{
				if (y - mCameraOffset + height >= 0)
				{
					if (prevIsGroup && menuTheme->Group.separatorColor != separatorColor)
						drawAcross(y - 2.0f, 1.0f, menuTheme->Group.separatorColor, menuTheme->Group.separatorColor);
					else if (separatorColor != 0)
						drawAcross(y, 1.0f, separatorColor, separatorColor);
				}

				y += height; // getRowHeight(mEntries.at(i).data);
				if (y - mCameraOffset > mSize.y())
					break;
			}

			prevIsGroup = mEntries[i].data.group;
		}

		drawAcross(y, 1.0f, separatorColor, separatorColor);
	}

	Renderer::popClipRect();

	if (mEntries.size() > 0)
	{
		// (at the edge of the screen in a page, as its rows)
		mScrollbar.setContainerBounds(getPosition() - Vector3f(mBleed, 0, 0), getSize() + Vector2f(mBleed * 2, 0));
		mScrollbar.setRange(0, getTotalRowHeight(), mSize.y());
		mScrollbar.setScrollPosition(mCameraOffset);
		mScrollbar.render(parentTrans);
	}
}

float ComponentList::getRowHeight(const ComponentListRow& row) const
{
	// (the name of a group is not an entry: nothing is left around it in tall rows)
	return std::max(row.group ? 0.0f : mMinRowHeight, getNaturalRowHeight(row) * mRowScale);
}

float ComponentList::getNaturalRowHeight(const ComponentListRow& row) const
{
	int sz = row.elements.size();
	if (sz == 0)
		return 0;
	else if (sz == 1)
		return row.elements[0].component->getSize().y();

	// returns the highest component height found in the row
	float height = 0;

	for(auto& elem : row.elements)
	{
		float h = elem.component->getSize().y();
		if (h > height)
			height = h;
	}

	return height;
}

float ComponentList::getTotalRowHeight() const
{
	float height = 0;
	for(auto it = mEntries.cbegin(); it != mEntries.cend(); it++)
		height += getRowHeight(it->data);

	return height;
}

void ComponentList::updateElementPosition(const ComponentListRow& row, float yOffset)
{
	if (yOffset < 0)
	{
		yOffset = 0;
		for (auto it = mEntries.cbegin(); it != mEntries.cend() && &it->data != &row; it++)
			yOffset += getRowHeight(it->data);
	}

	// assumes updateElementSize has already been called
	float rowHeight = getRowHeight(row);

	float x = row.selectable ? mRowPadding : 0;
	for(unsigned int i = 0; i < row.elements.size(); i++)
	{
		const auto comp = row.elements.at(i).component;
		
		// center vertically
		comp->setPosition(x, (rowHeight - comp->getSize().y()) / 2 + yOffset);
		x += comp->getSize().x();
	}
}

void ComponentList::updateElementSize(const ComponentListRow& row)
{
	if (row.group)
		row.elements.front().component->setPadding(Vector4f(mRowPadding, 0, mRowPadding, 0));

	const float room = mSize.x() - (row.selectable ? 2 * mRowPadding : 0);
	float width = room;
	std::shared_ptr<GuiComponent> widest;
	std::vector< std::shared_ptr<GuiComponent> > resizeVec;

	for(auto it = row.elements.cbegin(); it != row.elements.cend(); it++)
	{
		if(it->resize_width)
			resizeVec.push_back(it->component);
		else
		{
			width -= it->component->getSize().x();
			if (widest == nullptr || it->component->getSize().x() > widest->getSize().x())
				widest = it->component;
		}
	}

	// a value that is too long leaves some of the row to its name (it is cut, and moves when it is selected)
	const float least = room * 0.4f;
	if (room > 0 && !resizeVec.empty() && widest != nullptr && width < least && widest->getSize().x() > least - width)
	{
		widest->setSize(widest->getSize().x() - (least - width), widest->getSize().y());
		width = least;
	}

	// redistribute the "unused" width equally among the components with resize_width set to true
	width = width / resizeVec.size();
	for(auto it = resizeVec.cbegin(); it != resizeVec.cend(); it++)
	{
		(*it)->setSize(width, (*it)->getSize().y());
	}
}

void ComponentList::textInput(const char* text)
{
	if(!size())
		return;

	mEntries.at(mCursor).data.elements.back().component->textInput(text);
}

std::vector<HelpPrompt> ComponentList::getHelpPrompts()
{
	if (!size())
		return std::vector<HelpPrompt>();

	std::vector<HelpPrompt> prompts = mEntries.at(mCursor).data.elements.back().component->getHelpPrompts();

	if (size() > 1)
	{
		bool addMovePrompt = true;
		for (auto it = prompts.cbegin(); it != prompts.cend(); it++)
		{
			if (it->first == "up/down" || it->first == "up/down/left/right")
			{
				addMovePrompt = false;
				break;
			}
		}

		if (addMovePrompt)
			prompts.push_back(HelpPrompt("up/down", _("CHOOSE")));
	}

	return prompts;
}

bool ComponentList::moveCursor(int amt)
{
	bool ret = listInput(amt);
	listInput(0);
	return ret;
}

std::string ComponentList::getSelectedUserData()
{
	if (mCursor >= 0 && mCursor < mEntries.size())
		return mEntries[mCursor].object;

	return "";
}

bool ComponentList::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{
	Transform4x4f trans = parentTransform * getTransform();

	bool ret = false;

	mHotRow = -1;
		
	// (a row is pressed anywhere its color is)
	const float across = getSize().x() + 2 * mBleed;
	Transform4x4f ti = trans;
	ti.translate(-mBleed, 0);

	auto rect = Renderer::getScreenRect(ti, Vector2f(across, getSize().y()), true);
	if (x != -1 && y != -1 && rect.contains(x, y))
	{
		ret = true;

		ti.translate(0, -mCameraOffset);

		float ry = 0;

		for (unsigned int i = 0; i < mEntries.size(); i++)
		{
			auto& entry = mEntries.at(i);
			float rowHeight = getRowHeight(entry.data);

			if (entry.data.selectable && ry - mCameraOffset + rowHeight >= 0)
			{
				rect = Renderer::getScreenRect(ti, Vector2f(across, rowHeight), true);
				if (rect.contains(x, y))
				{
					mHotRow = i;
					break;
				}
			}

			ti.translate(0, rowHeight);
			ry += rowHeight;
			if (ry - mCameraOffset > mSize.y())
				break;
		}

		if (pResult != nullptr)
			pResult->push_back(this);
	}

	trans.translate(0, -mCameraOffset);

	for (int i = 0; i < getChildCount(); i++)
		ret |= getChild(i)->hitTest(x, y, trans, pResult);

	return ret;
}

bool ComponentList::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button == 1)
	{
		if (pressed)
		{
			if (mHotRow >= 0)
			{
				float camOffset = mCameraOffset;
				mCursor = mHotRow;
				onCursorChanged(CURSOR_STOPPED);
				mCameraOffset = camOffset;
				mPressedRow = mHotRow;
				mPressedTime = 0;
			}

			mIsDragging = false;
			mSlopPassed = false;
			mPressOrigin = Vector2i(x, y);
			mPressedPoint = Vector2i(x, y);
			mWindow->setMouseCapture(this);
		}
		else if (mWindow->hasMouseCapture(this))
		{
			mWindow->releaseMouseCapture();

			auto row = mPressedRow;
			mPressedRow = -1;
			mPressedPoint = Vector2i(-1, -1);

			auto dragging = mIsDragging;
			mIsDragging = false;

			if (!dragging && row == mHotRow && mCursor == row)
				mWindow->choose(this);
		}

		return true;
	}

	return false;
}

void ComponentList::onMouseMove(int x, int y)
{
	if (mPressedPoint.x() != -1 && mPressedPoint.y() != -1 && mWindow->hasMouseCapture(this))
	{
		// a finger shakes: a press is a tap until it has travelled more than the touch slop (then the scroll goes on from there)
		if (!mSlopPassed)
		{
			if (std::hypot((float)(x - mPressOrigin.x()), (float)(y - mPressOrigin.y())) <= Renderer::getTouchSlop())
				return;

			mSlopPassed = true;
			mPressedPoint = Vector2i(x, y);
		}

		mIsDragging = true;
		mHotRow = -1;

		float yOffset = 0;
		for (auto entry : mEntries)
			yOffset += getRowHeight(entry.data);

		yOffset -= getSize().y();
		if (yOffset <= 0)
			return;

		mCameraOffset += mPressedPoint.y() - y;

		if (mCameraOffset < 0 )
			mCameraOffset = 0;

		if (mCameraOffset > yOffset)
			mCameraOffset = yOffset;

		mPressedPoint = Vector2i(x, y);
	}
}

bool ComponentList::onMouseWheel(int delta)
{
	int newCursor = mCursor - delta;
	
	if (newCursor < 0)
		newCursor = 0;

	if (newCursor >= mEntries.size())
		newCursor = mEntries.size() - 1;

	while (newCursor >= 0 && newCursor < mEntries.size() && !mEntries[newCursor].data.selectable)
		newCursor += delta > 0 ? -1 : 1;

	if (newCursor >= 0 && newCursor < mEntries.size() && newCursor != mCursor)
	{
		mCursor = newCursor;
		onCursorChanged(CURSOR_STOPPED);
	}

	return true;
}

