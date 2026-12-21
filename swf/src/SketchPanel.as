// Sketching - SketchPanel.swf: the Sketch tab's panel in Extended Book Menu (loaded into its side panel;
// laid out 360 wide). It draws with the menu's kit (_global.EbmKit) and talks to the plugin with
// skse.plugins.Sketching.Call. The plugin keeps the state: the panel asks for it again whenever its
// revision changes (a key pressed, an undo...).
// Copyright (C) 2026 DEFAU7LT. GPL-3.0-or-later (see LICENSE).
class SketchPanel
{
	static var W: Number = 360;
	static var BRUSH_ROWS: Number = 3;  // two brushes a row
	static var BRUSH_H: Number = 44;
	static var LAYER_ROWS: Number = 3;
	static var PALETTE: Array = [0x1B1712, 0x3A2E1E, 0x6B4A2B, 0x8B5A2B, 0xA67C52, 0xC9A24A, 0xE0C27A, 0xF4EEDC, 0xFFFFFF, 0x7F7A70,
		0x7A1F1A, 0xA33A2E, 0xD0603A, 0x4E6B2E, 0x7E9A4A, 0x2E4E6B, 0x4A7AA6, 0x5B3A6B, 0x8E6BA8, 0x2B2B2E];
	static var TOOLS: Array = [["brush", "18,3 21,6 12,15 9,12 18,3|9,12 5,14 4,20 10,19 12,15"],
		["eraser", "8,20 3,15 13,5 21,13 14,20 8,20|8,10 16,18|14,20 21,20"], ["line", "4,20 20,4"], ["rect", "4,6 20,6 20,18 4,18 4,6"],
		["ellipse", "12,5 18,7 20,12 18,17 12,19 6,17 4,12 6,7 12,5"], ["picker", "17,3 21,7 18,10 14,6 17,3|15,8 6,17 5,20 8,19 17,10|6,17 8,19"]];
	static var TOOL_TIPS: Array = ["Brush", "Eraser", "Line", "Rectangle", "Ellipse", "Colour picker"];

	var mc: MovieClip;
	var kit: Object;
	var plugin: Object;
	var state: Object;
	var rev: Number = -1;
	var content: MovieClip;
	var brushTop: Number = 0;
	var layerTop: Number = 0;
	var dragging: Boolean = false;
	var nameCount: Number = 0;
	var draw: SketchBrush;  // draws the brushes' previews as the pages do

	static function main(holder: MovieClip): Void
	{
		var panel: SketchPanel = new SketchPanel(holder);
		holder.panel = panel;
	}

	function SketchPanel(holder: MovieClip)
	{
		mc = holder;
		kit = _global["EbmKit"];
		var g: Object = _global["skse"];
		plugin = g != undefined && g["plugins"] != undefined ? g["plugins"]["Sketching"] : undefined;
		if (kit == undefined || plugin == undefined) {
			trace("SketchPanel: " + (kit == undefined ? "no Extended Book Menu kit" : "no Sketching plugin"));
			return;
		}
		draw = new SketchBrush();
		var self: SketchPanel = this;
		mc.onEnterFrame = function(): Void { self.Poll(); };
		Refresh();
	}

	function Call(cmd: String, a, b): Object
	{
		return plugin != undefined ? plugin.Call(cmd, a, b) : undefined;
	}

	// a command; the state it gives back is shown
	function Run(cmd: String, a, b): Void
	{
		var s: Object = Object(Call(cmd, a, b));
		if (s != undefined && s.tool != undefined)
			Show(s);
	}

	function Poll(): Void
	{
		if (dragging)
			return;
		var r = Call("rev");
		if (r != undefined && Number(r) != rev)
			Refresh();
	}

	function Refresh(): Void
	{
		var s: Object = Object(Call("state"));
		if (s != undefined && s.tool != undefined)
			Show(s);
	}

	function Show(s: Object): Void
	{
		state = s;
		rev = Number(s.rev);
		draw.SetBrushes(s.brushes);
		if (content != undefined)
			content.removeMovieClip();
		content = mc.createEmptyMovieClip("content", 1);
		BuildTools();
		BuildBrushes();
		BuildSliders();
		BuildColors();
		BuildLayers();
		BuildActions();
		Hints();
	}

	function Hints(): Void
	{
		var k: Object = state.keys;
		kit.SetHints("sketch", [[k.brush, "Brush"], [k.eraser, "Eraser"], ["Ctrl", "Straight line"], ["Alt", "Pick colour"], ["Wheel", "Size"],
			["1-0", "Opacity"], [k.swap, "Swap colours"], ["Ctrl+Z", "Undo"], [k.toggle, "Drawing on / off"]]);
	}

	function Label(parent: MovieClip, text: String, x: Number, y: Number, w: Number, size: Number, color: Number, align: String): TextField
	{
		return kit.Label(parent, text, x, y, w, size + 8, size, color, "$EverywhereFont", align);
	}

	function Head(text: String, y: Number): Void
	{
		Label(content, text, 0, y, 240, 12, kit.colors.muted, "left");
	}

	// --- tools ------------------------------------------------------------------------------------------
	function BuildTools(): Void
	{
		Head(state.drawing ? "TOOLS" : "TOOLS  (drawing is off: " + state.keys.toggle + ")", 0);
		var self: SketchPanel = this;
		for (var i: Number = 0; i < SketchPanel.TOOLS.length; i++) {
			var id: String = SketchPanel.TOOLS[i][0];
			var b: MovieClip = kit.Button(content, i * 61, 20, 54, 40, "", MakeTool(id), "field");
			kit.Icon(b, SketchPanel.TOOLS[i][1], 15, 8, 24, kit.colors.text);
			if (state.tool == id)
				kit.SetOn(b, true);
		}
	}

	function MakeTool(id: String): Function
	{
		var self: SketchPanel = this;
		return function(): Void { self.Run("tool", id); };
	}

	// --- brushes ----------------------------------------------------------------------------------------
	function BuildBrushes(): Void
	{
		var list: Array = state.brushes;
		var per: Number = SketchPanel.BRUSH_ROWS * 2;
		if (brushTop >= list.length)
			brushTop = 0;
		Head("BRUSHES  " + (brushTop + 1) + "-" + Math.min(list.length, brushTop + per) + " of " + list.length, 70);
		var self: SketchPanel = this;
		// the brush files again (made or changed while the game runs)
		kit.Button(content, 196, 66, 78, 22, "Reload", function(): Void { self.Run("reloadBrushes"); self.kit.Toast("Brushes reloaded"); }, "field");
		if (list.length > per) {
			var up: MovieClip = kit.Button(content, 280, 66, 36, 22, "", function(): Void { self.PageBrushes(-1); }, "field");
			kit.Icon(up, "up", 8, -1, 20, kit.colors.text);
			var down: MovieClip = kit.Button(content, 322, 66, 36, 22, "", function(): Void { self.PageBrushes(1); }, "field");
			kit.Icon(down, "down", 8, 1, 20, kit.colors.text);
		}
		for (var i: Number = 0; i < per && brushTop + i < list.length; i++) {
			var br: Object = list[brushTop + i];
			var x: Number = (i % 2) * 184;
			var y: Number = 94 + Math.floor(i / 2) * (SketchPanel.BRUSH_H + 6);
			var b: MovieClip = kit.Button(content, x, y, 176, SketchPanel.BRUSH_H, "", MakeBrush(String(br.id)), "field");
			Label(b, String(br.name), 10, 3, 160, 11, kit.colors.muted, "left");
			Preview(b, br);
			if (state.brush == br.id && (state.tool == "brush" || state.tool == "line" || state.tool == "rect" || state.tool == "ellipse"))
				kit.SetOn(b, true);
		}
	}

	// a stroke drawn with the brush, as on the page (a wave across the button, thinner in the middle)
	function Preview(b: MovieClip, br: Object): Void
	{
		var pv: MovieClip = b.createEmptyMovieClip("pv", 6);
		var kind: String = String(br.kind);
		var cap: Number = kind == "stamp" || kind == "image" ? 13 : kind == "pen" || kind == "pencil" ? 5 : 8;
		var size: Number = Math.min(Number(br.size), cap);
		var p: Array = [];
		var n: Number = 28;
		for (var k: Number = 0; k <= n; k++) {
			var t: Number = k / n;
			p.push(14 + t * 148);
			p.push(29 + Math.sin(t * Math.PI * 2) * 5);
			p.push(1 - Math.sin(t * Math.PI) * 0.35 * Number(br.thin));
		}
		draw.DrawStroke(pv, { b: br.id, c: kit.colors.text, s: size, o: Number(br.opacity), k: 0, f: false, seed: 7, p: p }, 1, 1);
	}

	function MakeBrush(id: String): Function
	{
		var self: SketchPanel = this;
		return function(): Void { self.Run("brush", id); };
	}

	function PageBrushes(dir: Number): Void
	{
		var per: Number = SketchPanel.BRUSH_ROWS * 2;
		var n: Number = state.brushes.length;
		var last: Number = Math.floor((n - 1) / per) * per;
		if (dir > 0)
			brushTop = brushTop + per <= last ? brushTop + per : 0;
		else
			brushTop = brushTop > 0 ? brushTop - per : last;
		Show(state);
	}

	// --- sliders ----------------------------------------------------------------------------------------
	function BuildSliders(): Void
	{
		var eraser: Boolean = state.tool == "eraser";
		var size: Number = eraser ? state.eraserSize : state.size;
		var lo: Number = eraser ? 1 : state.minSize, hi: Number = eraser ? 200 : state.maxSize;
		Slider(248, (eraser ? "Eraser size  " : "Size  ") + Round1(size), Log(size, lo, hi), "size", lo, hi, true);
		Slider(292, "Opacity  " + Math.round(state.opacity * 100) + "%", (state.opacity - 0.02) / 0.98, "opacity", 0.02, 1, false);
		Slider(336, "Stabilizer  " + Math.round(state.stab / 0.95 * 100) + "%", state.stab / 0.95, "stab", 0, 0.95, false);
	}

	function Round1(n: Number): String
	{
		return String(Math.round(n * 10) / 10);
	}

	function Log(v: Number, lo: Number, hi: Number): Number
	{
		return (Math.log(v) - Math.log(lo)) / (Math.log(hi) - Math.log(lo));
	}

	// a bar 0-1 with a knob: dragged, it says the value; let go, it is set
	function Slider(y: Number, text: String, t: Number, cmd: String, lo: Number, hi: Number, bLog: Boolean): Void
	{
		var label: TextField = Label(content, text, 0, y, 240, 13, kit.colors.text, "left");
		var bar: MovieClip = content.createEmptyMovieClip("bar" + (nameCount++), content.getNextHighestDepth());
		bar._y = y + 24;
		kit.Rect(bar, 0, -8, SketchPanel.W, 20, 0, 0, undefined, 0, 0);  // the hit area
		kit.Rect(bar, 0, 0, SketchPanel.W, 4, 0xFFFFFF, 14, undefined, 0, 2);
		var fill: MovieClip = bar.createEmptyMovieClip("fill", 2);
		var knob: MovieClip = bar.createEmptyMovieClip("knob", 3);
		var self: SketchPanel = this;
		var place: Function = function(f: Number): Void {
			f = Math.max(0, Math.min(1, f));
			fill.clear();
			self.kit.Rect(fill, 0, 0, Math.max(2, f * SketchPanel.W), 4, self.kit.colors.gold, 85, undefined, 0, 2);
			knob.clear();
			self.kit.Rect(knob, f * SketchPanel.W - 6, -6, 12, 16, self.kit.colors.gold, 100, 0x000000, 40, 3);
		};
		place(t);
		var value: Function = function(f: Number): Number {
			f = Math.max(0, Math.min(1, f));
			return bLog ? Math.exp(Math.log(lo) + f * (Math.log(hi) - Math.log(lo))) : lo + f * (hi - lo);
		};
		var show: Function = function(v: Number): Void {
			var head: String = text.substr(0, text.indexOf("  "));
			if (cmd == "size")
				self.kit.SetLabel(label, head + "  " + self.Round1(v));
			else if (cmd == "opacity")
				self.kit.SetLabel(label, head + "  " + Math.round(v * 100) + "%");
			else
				self.kit.SetLabel(label, head + "  " + Math.round(v / 0.95 * 100) + "%");
		};
		bar.onPress = function(): Void {
			self.dragging = true;
			var f: Number = this._xmouse / SketchPanel.W;
			place(f);
			show(value(f));
			this.onMouseMove = function(): Void {
				var g: Number = this._xmouse / SketchPanel.W;
				place(g);
				show(value(g));
			};
		};
		bar.onRelease = bar.onReleaseOutside = function(): Void {
			this.onMouseMove = undefined;
			self.dragging = false;
			self.Run(cmd, value(this._xmouse / SketchPanel.W));
		};
	}

	// --- colours ----------------------------------------------------------------------------------------
	function BuildColors(): Void
	{
		Head("COLOUR", 380);
		var self: SketchPanel = this;
		// the second colour behind the first (X swaps them)
		var back: MovieClip = kit.Button(content, 16, 416, 34, 34, "", function(): Void { self.Run("swap"); }, "field");
		Swatch(back, 3, 3, 28, state.color2);
		var front: MovieClip = kit.Button(content, 0, 400, 34, 34, "", function(): Void { self.Run("swap"); }, "field");
		Swatch(front, 3, 3, 28, state.color);
		for (var i: Number = 0; i < SketchPanel.PALETTE.length; i++) {
			var c: Number = SketchPanel.PALETTE[i];
			var x: Number = 62 + (i % 10) * 30;
			var y: Number = 400 + Math.floor(i / 10) * 30;
			var b: MovieClip = kit.Button(content, x, y, 26, 26, "", MakeColor(c), "field");
			Swatch(b, 3, 3, 20, c);
			if (c == state.color)
				kit.SetOn(b, true);
		}
	}

	// a colour on a button: in a clip of its own over the button's background (drawn on the button
	// itself it would be under it)
	function Swatch(b: MovieClip, x: Number, y: Number, side: Number, c: Number): Void
	{
		var sw: MovieClip = b.createEmptyMovieClip("sw", 5);
		kit.Rect(sw, x, y, side, side, c, 100, 0xFFFFFF, 25, 2);
	}

	function MakeColor(c: Number): Function
	{
		var self: SketchPanel = this;
		return function(): Void { self.Run("color", c); };
	}

	// --- layers -----------------------------------------------------------------------------------------
	function BuildLayers(): Void
	{
		var layers: Array = state.layers;
		Head("LAYERS", 466);
		var self: SketchPanel = this;
		var buttons: Array = [["+", "layerAdd", 0], ["-", "layerDelete", 0], ["up", "layerMove", 1], ["down", "layerMove", -1]];
		for (var i: Number = 0; i < buttons.length; i++) {
			var b: MovieClip = kit.Button(content, 214 + i * 37, 460, 32, 24, buttons[i][0] == "up" || buttons[i][0] == "down" ? "" : String(buttons[i][0]),
				MakeRun(String(buttons[i][1]), buttons[i][2]), "field");
			if (buttons[i][0] == "up" || buttons[i][0] == "down")
				kit.Icon(b, String(buttons[i][0]), 6, 0, 20, kit.colors.text);
		}
		// top first, as in paint programs
		var rows: Number = SketchPanel.LAYER_ROWS;
		var n: Number = layers.length;
		var activeAt: Number = 0;
		for (var j: Number = 0; j < n; j++)
			if (layers[n - 1 - j].id == state.active)
				activeAt = j;
		if (activeAt < layerTop)
			layerTop = activeAt;
		if (activeAt >= layerTop + rows)
			layerTop = activeAt - rows + 1;
		for (var r: Number = 0; r < rows && layerTop + r < n; r++) {
			var l: Object = layers[n - 1 - (layerTop + r)];
			var y: Number = 490 + r * 30;
			var row: MovieClip = kit.Button(content, 0, y, 290, 27, "", MakeRun("layerSelect", l.id), "field");
			if (l.id == state.active)
				kit.SetOn(row, true);
			Label(row, String(l.name) + (l.locked ? "  (locked)" : ""), 40, 4, 180, 13, l.visible ? kit.colors.text : kit.colors.muted, "left");
			Label(row, Math.round(l.opacity * 100) + "%", 222, 4, 60, 13, kit.colors.muted, "right");
			var eye: MovieClip = kit.Button(content, 6, y + 3, 26, 21, "", MakeRun2("layerVisible", l.id, !l.visible), "field");
			kit.Icon(eye, l.visible ? "4,12 8,8 12,7 16,8 20,12 16,16 12,17 8,16 4,12|11,11 13,11 13,13 11,13 11,11" : "4,12 20,12", 3, -1, 20,
				kit.colors.text);
			// the opacity: a click goes 100 / 75 / 50 / 25 %
			var next: Number = l.opacity > 0.8 ? 0.75 : l.opacity > 0.6 ? 0.5 : l.opacity > 0.35 ? 0.25 : 1;
			kit.Button(content, 296, y, 30, 27, "%", MakeRun2("layerOpacity", l.id, next), "field");
			kit.Button(content, 330, y, 30, 27, l.locked ? "L" : "-", MakeRun2("layerLock", l.id, !l.locked), "field");
		}
	}

	function MakeRun(cmd: String, a): Function
	{
		var self: SketchPanel = this;
		return function(): Void { self.Run(cmd, a); };
	}

	function MakeRun2(cmd: String, a, b): Function
	{
		var self: SketchPanel = this;
		return function(): Void { self.Run(cmd, a, b); };
	}

	// --- actions ----------------------------------------------------------------------------------------
	function BuildActions(): Void
	{
		var y: Number = 630 - 34;
		var undo: MovieClip = kit.Button(content, 0, y, 56, 32, "", MakeRun("undo"), "field");
		kit.Icon(undo, "undo", 16, 4, 24, state.canUndo ? kit.colors.text : kit.colors.muted);
		var redo: MovieClip = kit.Button(content, 61, y, 56, 32, "", MakeRun("redo"), "field");
		kit.Icon(redo, "redo", 16, 4, 24, state.canRedo ? kit.colors.text : kit.colors.muted);
		var mirror: MovieClip = kit.Button(content, 122, y, 56, 32, "Mirror", MakeRun("mirror", !state.mirror), "field");
		if (state.mirror)
			kit.SetOn(mirror, true);
		var grid: MovieClip = kit.Button(content, 183, y, 56, 32, "Grid", MakeRun("grid", !state.grid), "field");
		if (state.grid)
			kit.SetOn(grid, true);
		var fill: MovieClip = kit.Button(content, 244, y, 56, 32, "Fill", MakeRun("fill", !state.fill), "field");
		if (state.fill)
			kit.SetOn(fill, true);
		kit.Button(content, 305, y, 55, 32, "Clear", MakeRun("clear"), "danger");
	}
}
