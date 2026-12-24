/****************************************************************************
 * libgui Template
 * Daryl Borth 2026
 * layoutdemo.cpp
 ***************************************************************************/
#include "layoutdemo.h"

const char * GuiSchemePopover::schemeName(int n)
{
	static const char * const names[SCHEMES] = { "Arrow keys", "Joystick", "Mouse" };
	return names[n];
}

GuiSchemePopover::GuiSchemePopover(const GuiPopover::Anchor& anchor, GuiTrigger * trigger, int screenWidth, int screenHeight) :
	GuiPopover(anchor, Insets(8, 8, 24), screenWidth, screenHeight), picked(-1)
{
	ui.setTrigger(trigger);
	const GuiTheme& t = ui.theme();
	const int rowW = 200, rowH = 40, pad = 12;
	const int panelW = rowW + 2 * pad, panelH = SCHEMES * rowH + (SCHEMES - 1) * (int)t.spacing + 2 * pad;

	GuiLayout& rows = ui.column().gap(t.spacing);
	for(int i = 0; i < SCHEMES; i++)
		rows.add(ui.button(schemeName(i)).size(rowW, rowH).onClick([this, i]{ picked = i; dismiss(); }));

	setPanel(ui.card().selectable(false).size(panelW, panelH).pad(pad, pad).add(rows));
}

int GuiLayoutDemo::battery(int n) const
{
	return players[n].battery - (frame / 120) % 10; // draining, to show bound text updating
}

// One player's card. Selecting it (pointer or D-pad) lights it up; clicking it runs onClick.
GuiCard& GuiLayoutDemo::playerCard(int n)
{
	const int cw = platform->getVideo()->getScreenWidth() - 48;

	return ui.card().size(cw, 0)
		.onFocus([this, n]{ focused = n; status = GuiFormat("Selected player %d", n + 1); })
		.onClick([this, n]{ status = GuiFormat("Opened player %d", n + 1); })
		.add(ui.column().gap(ui.theme().spacing)
			.add(ui.row().size(cw - 24, 0).gap(8).align(LAYOUT_ALIGN::CENTRE)
				.add(ui.label(n == 0 ? "P1" : "P2").fontSize(22).accent())
				.add(ui.label(players[n].device), GuiItem().grow(1))
				.add(ui.label().bind([this, n](UiText& t){ t.format("battery %d%%", battery(n)); }).fontSize(16).muted()))
			.add(ui.row().gap(8).align(LAYOUT_ALIGN::CENTRE)
				.add(ui.chip(players[n].role))
				.add(ui.label(players[n].scheme).fontSize(16).muted())));
}

GuiLayoutDemo::GuiLayoutDemo(GuiTrigger * trigger) :
	frame(0), focused(-1), status("Move with the D-pad or the pointer"), backBtn(nullptr), configBtn(nullptr), schemeBtn(nullptr), scheme(0)
{
	players[0] = Player{ "Wiimote + Nunchuk", "Joystick 1", "Arrow keys", 80 };
	players[1] = Player{ "Classic Controller", "Keys + mouse", "Arrow keys", 45 };

	ui.setTrigger(trigger);
	const GuiTheme& t = ui.theme();

	ui.bind([this]{ frame++; });

	// fill the screen: full width, with the spare height shared out between the sections
	const int sw = platform->getVideo()->getScreenWidth();
	const int cw = sw - 48;
	const int bw = (cw - 2 * ((int)t.spacing + 4)) / 3;
	this->size(sw, platform->getVideo()->getScreenHeight());
	this->pad(24, 16);

	// title on the left, scheme on the right
	this->gap(t.spacing + 4);
	this->add(ui.row().size(cw, 0)
		.add(ui.label("Controllers").fontSize(28))
		.addSpace()
		.add(ui.label().bind([this](UiText& t){ t.format("Scheme: %s", GuiSchemePopover::schemeName(scheme)); }).fontSize(18).accent()));

	this->addSpace();
	this->add(ui.column().gap(t.spacing)
		.add(playerCard(0))
		.add(playerCard(1)));

	this->addSpace();

	// four facts on a plain (non-selectable) panel
	this->add(ui.card().selectable(false).style(t.panelStyle()).pad(14, 10)
		.add(ui.grid(2).size(cw - 28, 0).gap(0, 6)
			.add(ui.label("USB keyboard: connected").fontSize(15).muted())
			.add(ui.label("USB mouse: none").fontSize(15).muted())
			.add(ui.label("Wiimote IR: no (Nunchuk)").fontSize(15).muted())
			.add(ui.label("GamePad touch: n/a").fontSize(15).muted())));

	this->addSpace();

	// five buttons in rows of three. Identify only works once a card has been visited.
	GuiTextButton& back = ui.button("Go Back").size(bw, 44);
	backBtn = &back;
	GuiTextButton& config = ui.button("Config").size(bw, 44);
	configBtn = &config;
	GuiTextButton& schemeAsk = ui.button("Scheme").size(bw, 44);	// no callback: the page loop polls it and opens a GuiSchemePopover
	schemeBtn = &schemeAsk;
	this->add(ui.grid(3).gap(t.spacing + 4)
		.add(ui.button("Test").size(bw, 44).onClick([this]{ status = "Test pressed"; }))
		.add(schemeAsk)
		.add(ui.button("Reset").size(bw, 44).onClick([this]{ status = "Reset pressed"; }))
		.add(ui.button("Identify").size(bw, 44)
			.onClick([this]{ status = GuiFormat("Identifying player %d", focused + 1); })
			.enabledWhen([this]{ return focused >= 0; }))
		.add(config)
		.add(back));

	this->addSpace();
	this->add(ui.label().bind([this](UiText& t){ t.set(status.c_str()); }).fontSize(16).muted());

	this->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	this->setPosition(0, 0);
	ui.attachTo(*this);
}
