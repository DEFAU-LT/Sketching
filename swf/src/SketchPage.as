// Sketching - SketchPage.swf, loaded by the plugin into the Book Menu's page movie (book.swf), whose
// clips the game draws onto the book's pages. It draws what the plugin sends: each page's strokes, in
// its layers, over the text (BookMenu.BookMenuInstance.Slots[i]: the page images 0-3).
// Copyright (C) 2026 DEFAU7LT. GPL-3.0-or-later (see LICENSE).
//
// Strokes come as { b brush id, c colour, s size, o opacity, k kind (0 path, 1 line, 2 rect, 3 ellipse),
// f filled, seed, l layer id, p [x, y, w, x, y, w...] } with x, y fractions of the page's text area.
// Everything is vector shapes (Skyrim's Flash cannot paint into pixel images); finished layers are
// cached as pictures (cacheAsBitmap) so the page does not redraw every shape each frame.
class SketchPage
{
	static var GRID: Number = 25;          // grid spacing (page pixels)
	static var GUIDE: Number = 0x3A6EA5;   // grid and mirror line colour
	
	var holder: MovieClip;
	var plugin: Object;
	var draw: SketchBrush;   // the brushes and the drawing of strokes (shared with the panel's previews)
	// the stroke being drawn
	var liveSlot: Number = -1;
	var liveStroke: Object;
	var liveMirror: Boolean = false;
	var liveX: Array;
	var liveY: Array;
	var liveW: Array;
	var liveDrawn: Number = 0;   // points drawn so far
	var liveRng: Number = 1;
	// guides
	var guidesOn: Boolean = false;
	var gridOn: Boolean = false;
	var mirrorOn: Boolean = false;
	var hoverSlot: Number = -1;

	// -main: on the first frame, with the clip the plugin loaded us into (_root.sketching)
	static function main(mc: MovieClip): Void
	{
		var page: SketchPage = new SketchPage(mc);
		mc.page = page;
	}

	function SketchPage(mc: MovieClip)
	{
		holder = mc;
		draw = new SketchBrush();
		var g: Object = _global["skse"];
		plugin = g != undefined && g["plugins"] != undefined ? g["plugins"]["Sketching"] : undefined;
		var self: SketchPage = this;
		mc.SetBrushes = function(list: Array): Void { self.draw.SetBrushes(list); self.Log("brushes: " + list.length); };
		mc.Tokens = function(): Array { return self.Tokens(); };
		mc.Render = function(slot: Number, layers: Array, strokes: Array, token: String, ref: Object): Void { self.Render(slot, layers, strokes, token, ref); };
		mc.Append = function(slot: Number, stroke: Object, token: String): Void { self.Append(slot, stroke, token); };
		mc.ClearSlot = function(slot: Number): Void { self.ClearSlot(slot); };
		mc.LiveBegin = function(slot: Number, stroke: Object, mirror: Boolean): Void { self.LiveBegin(slot, stroke, mirror); };
		mc.LiveAdd = function(pts: Array): Void { self.LiveAdd(pts); };
		mc.LiveShape = function(slot: Number, stroke: Object, mirror: Boolean): Void { self.LiveShape(slot, stroke, mirror); };
		mc.LiveEnd = function(): Void { self.LiveEnd(); };
		mc.Hover = function(slot: Number, x: Number, y: Number, r: Number, style: Number): Void { self.Hover(slot, x, y, r, style); };
		mc.ToPage = function(slot: Number, fx: Number, fy: Number, vx: Number, vy: Number, vw: Number, vh: Number): Array { return self.ToPage(slot, fx, fy, vx, vy, vw, vh); };
		mc.Guides = function(bOn: Boolean, bGrid: Boolean, bMirror: Boolean): Void { self.Guides(bOn, bGrid, bMirror); };
		mc.ready = true;
		Log("SketchPage ready (" + (Book() != undefined ? "pages found" : "PAGES NOT FOUND: is Dynamic Book Framework's book.swf installed?") + ")");
	}

	function Log(text: String): Void
	{
		if (plugin != undefined)
			plugin.Call("log", text);
	}

	// --- the page movie ------------------------------------------------------------------------------
	function Book(): Object
	{
		var c: Object = _global["BookMenu"];
		return c != undefined ? c["BookMenuInstance"] : undefined;
	}

	function SlotClip(i: Number): MovieClip
	{
		var b: Object = Book();
		return b != undefined ? b["Slots"][i] : undefined;
	}

	function PageW(): Number
	{
		var mc: MovieClip = SlotClip(0);
		return mc != undefined && mc["PageTextField"] != undefined ? mc["PageTextField"]._width : 300;
	}

	function PageH(): Number
	{
		var b: Object = Book();
		return b != undefined && b["iMaxPageHeight"] != undefined ? b["iMaxPageHeight"] : 475;
	}

	// our clip on a slot (made if asked)
	function Root(i: Number, make: Boolean): MovieClip
	{
		var mc: MovieClip = SlotClip(i);
		if (mc == undefined)
			return undefined;
		var r: MovieClip = mc["sb_mc"];
		if (r == undefined && make) {
			r = mc.createEmptyMovieClip("sb_mc", mc.getNextHighestDepth());
			r.token = "";
		}
		return r;
	}

	function Tokens(): Array
	{
		var out: Array = [PageW(), PageH()];
		for (var i: Number = 0; i < 4; i++) {
			var r: MovieClip = Root(i, false);
			out.push(r != undefined && r.token != undefined ? String(r.token) : "");
		}
		return out;
	}

	// --- whole pages -----------------------------------------------------------------------------------
	function ClearSlot(slot: Number): Void
	{
		var r: MovieClip = Root(slot, false);
		if (r != undefined)
			r.removeMovieClip();
	}

	function Render(slot: Number, layers: Array, strokes: Array, token: String, ref: Object): Void
	{
		ClearSlot(slot);
		var r: MovieClip = Root(slot, true);
		if (r == undefined)
			return;
		var w: Number = PageW(), h: Number = PageH();
		if (ref != undefined && ref.src != undefined)
			Reference(r, String(ref.src), Number(ref.o), w, h);
		var byId: Object = {};
		var top: MovieClip;
		for (var i: Number = 0; i < layers.length; i++) {
			var l: Object = layers[i];
			var mc: MovieClip = r.createEmptyMovieClip("L" + l.id, i + 1);
			mc._alpha = l.o * 100;
			mc._visible = l.v;
			byId["L" + l.id] = mc;
			top = mc;
		}
		for (var j: Number = 0; j < strokes.length; j++) {
			var s: Object = strokes[j];
			var target: MovieClip = byId["L" + s.l];
			if (target == undefined)
				target = top;
			if (target != undefined)
				draw.DrawStroke(target, s, w, h);
		}
		for (var k: String in byId)
			byId[k].cacheAsBitmap = true;
		r.token = token;
		DrawGuides(slot);
		if (liveSlot == slot)
			RedrawLive();
	}

	// a reference picture, under the layers (depth 0; they start at 1): fitted into the page, centred
	function Reference(r: MovieClip, src: String, o: Number, w: Number, h: Number): Void
	{
		var outer: MovieClip = r.createEmptyMovieClip("ref", 0);
		outer._alpha = o * 100;
		var inner: MovieClip = outer.createEmptyMovieClip("pic", 1);
		var loader: MovieClipLoader = new MovieClipLoader();
		var listener: Object = {};
		var self: SketchPage = this;
		listener.onLoadInit = function(target: MovieClip): Void {
			var pw: Number = target._width, ph: Number = target._height;
			if (!(pw > 0) || !(ph > 0))
				return;
			var k: Number = Math.min(w / pw, h / ph);
			target._xscale = target._yscale = k * 100;
			target._x = (w - pw * k) / 2;
			target._y = (h - ph * k) / 2;
		};
		listener.onLoadError = function(target: MovieClip, code: String): Void {
			self.Log("reference " + src + " not loaded (" + code + ")");
		};
		loader.addListener(listener);
		loader.loadClip(src, inner);
	}

	function Append(slot: Number, stroke: Object, token: String): Void
	{
		var r: MovieClip = Root(slot, false);
		if (r == undefined)
			return;  // the page is drawn whole on the next frame
		var target: MovieClip = r["L" + stroke.l];
		if (target == undefined)
			return;
		draw.DrawStroke(target, stroke, PageW(), PageH());
		r.token = token;
	}

	// --- the stroke being drawn ---------------------------------------------------------------------
	function LiveClips(): Array
	{
		var r: MovieClip = Root(liveSlot, true);
		if (r == undefined)
			return [];
		var a: MovieClip = r["live"];
		if (a == undefined) {
			a = r.createEmptyMovieClip("live", 100);
			if (liveStroke.o < 0.98) {
				a._alpha = liveStroke.o * 100;
				a.blendMode = "layer";
			}
		}
		if (!liveMirror)
			return [a];
		var m: MovieClip = r["liveM"];
		if (m == undefined) {
			m = r.createEmptyMovieClip("liveM", 99);
			m._alpha = a._alpha;
			m.blendMode = a.blendMode;
		}
		return [a, m];
	}

	function LiveBegin(slot: Number, stroke: Object, mirror: Boolean): Void
	{
		LiveEnd();
		liveSlot = slot;
		liveStroke = stroke;
		liveMirror = mirror;
		liveX = [];
		liveY = [];
		liveW = [];
		draw.liveCarry = 0;
		liveDrawn = 0;
		draw.Seed(stroke.seed);
		liveRng = draw.rng;
	}

	function LiveAdd(pts: Array): Void
	{
		if (liveSlot < 0 || liveStroke == undefined)
			return;
		var w: Number = PageW(), h: Number = PageH();
		for (var i: Number = 0; i + 2 < pts.length; i += 3) {
			liveX.push(pts[i] * w);
			liveY.push(pts[i + 1] * h);
			liveW.push(pts[i + 2]);
		}
		DrawLiveFrom(liveDrawn);
		liveDrawn = liveX.length;
	}

	function DrawLiveFrom(from: Number): Void
	{
		var clips: Array = LiveClips();
		if (clips.length == 0)
			return;
		var b: Object = draw.BrushOf(liveStroke.b);
		var alpha: Number = liveStroke.o < 0.98 ? 1 : liveStroke.o;
		var keepCarry: Number = draw.liveCarry;
		draw.rng = liveRng;
		draw.Paint(clips[0], b, liveX, liveY, liveW, liveStroke.s, liveStroke.c, alpha, from, true, false);
		if (clips.length > 1) {
			var w: Number = PageW();
			var mx: Array = [];
			for (var i: Number = 0; i < liveX.length; i++)
				mx.push(w - liveX[i]);
			var after: Number = draw.liveCarry;
			draw.liveCarry = keepCarry;
			draw.Paint(clips[1], b, mx, liveY, liveW, liveStroke.s, liveStroke.c, alpha, from, true, false);
			draw.liveCarry = after;
		}
		liveRng = draw.rng;
	}

	// the live stroke again from its start (the page under it was redrawn)
	function RedrawLive(): Void
	{
		if (liveStroke == undefined || liveX == undefined)
			return;
		draw.liveCarry = 0;
		draw.Seed(liveStroke.seed);
		liveRng = draw.rng;
		DrawLiveFrom(0);
		liveDrawn = liveX.length;
	}

	function LiveShape(slot: Number, stroke: Object, mirror: Boolean): Void
	{
		LiveEnd();
		liveSlot = slot;
		var r: MovieClip = Root(slot, true);
		if (r == undefined)
			return;
		var w: Number = PageW(), h: Number = PageH();
		var a: MovieClip = r.createEmptyMovieClip("live", 100);
		draw.DrawStroke(a, stroke, w, h);
		if (mirror) {
			var m: MovieClip = r.createEmptyMovieClip("liveM", 99);
			var copy: Object = {};
			for (var k: String in stroke)
				copy[k] = stroke[k];
			var p: Array = [];
			for (var i: Number = 0; i < stroke.p.length; i += 3)
			{
				p.push(1 - stroke.p[i]);
				p.push(stroke.p[i + 1]);
				p.push(stroke.p[i + 2]);
			}
			copy.p = p;
			draw.DrawStroke(m, copy, w, h);
		}
	}

	function LiveEnd(): Void
	{
		if (liveSlot >= 0) {
			var r: MovieClip = Root(liveSlot, false);
			if (r != undefined) {
				r["live"].removeMovieClip();
				r["liveM"].removeMovieClip();
			}
		}
		liveSlot = -1;
		liveStroke = undefined;
		liveX = undefined;
	}

	// --- the cursor's ring, the guides --------------------------------------------------------------
	function Hover(slot: Number, x: Number, y: Number, r: Number, style: Number): Void
	{
		if (hoverSlot >= 0 && hoverSlot != slot) {
			var old: MovieClip = Root(hoverSlot, false);
			if (old != undefined)
				old["ring"].removeMovieClip();
		}
		hoverSlot = slot;
		if (slot < 0)
			return;
		var root: MovieClip = Root(slot, true);
		if (root == undefined)
			return;
		var ring: MovieClip = root["ring"];
		if (ring == undefined)
			ring = root.createEmptyMovieClip("ring", 102);
		ring.clear();
		var px: Number = x * PageW(), py: Number = y * PageH();
		if (style == 2) {
			// the picker: a cross
			ring.lineStyle(1, 0x000000, 70);
			ring.moveTo(px - 7, py);
			ring.lineTo(px + 7, py);
			ring.moveTo(px, py - 7);
			ring.lineTo(px, py + 7);
			return;
		}
		ring.lineStyle(1.4, 0xFFFFFF, 55);
		draw.Circle(ring, px, py, r + 0.7);
		ring.lineStyle(0.8, style == 1 ? 0x8A1A1A : 0x000000, 70);
		draw.Circle(ring, px, py, r);
	}

	// Where a point of the page image lands on a slot, in the drawing's units (0-1 of PageW, PageH from our
	// clip's origin). fx, fy: 0-1 across the area the game draws this movie into on the page (the framework's
	// PagePoint.fx/fy). That area shows the stage's visible rectangle (the movie is displayed into it with its
	// own scale mode), so the point on the stage is visible rectangle + f * size; the slot's clip then says
	// where that is for it. vx, vy, vw, vh: that rectangle as the plugin read it from GFx (vw 0: not known,
	// Stage.visibleRect is asked instead).
	function ToPage(slot: Number, fx: Number, fy: Number, vx: Number, vy: Number, vw: Number, vh: Number): Array
	{
		var r: MovieClip = Root(slot, true);
		if (r == undefined)
			return undefined;
		if (!(vw > 0) || !(vh > 0)) {
			var vr: Object = Stage["visibleRect"];
			if (vr == undefined || !(vr.width > 0) || !(vr.height > 0))
				return undefined;
			vx = vr.x;
			vy = vr.y;
			vw = vr.width;
			vh = vr.height;
		}
		var pt: Object = { x: vx + fx * vw, y: vy + fy * vh };
		r.globalToLocal(pt);
		return [pt.x / PageW(), pt.y / PageH()];
	}

	function Guides(bOn: Boolean, bGrid: Boolean, bMirror: Boolean): Void
	{
		guidesOn = bOn;
		gridOn = bGrid;
		mirrorOn = bMirror;
		for (var i: Number = 0; i < 4; i++)
			DrawGuides(i);
		if (!bOn)
			Hover(-1, 0, 0, 0, 0);
	}

	function DrawGuides(slot: Number): Void
	{
		var root: MovieClip = Root(slot, guidesOn && (gridOn || mirrorOn));
		if (root == undefined)
			return;
		var g: MovieClip = root["guides"];
		if (g == undefined)
			g = root.createEmptyMovieClip("guides", 101);
		g.clear();
		if (!guidesOn)
			return;
		var w: Number = PageW(), h: Number = PageH();
		if (gridOn) {
			// every line plain enough to follow, every fourth (100 px) stronger, as on squared paper
			var n: Number = 0;
			for (var x: Number = 0; x <= w + 0.1; x += SketchPage.GRID) {
				g.lineStyle(n % 4 == 0 ? 1.2 : 0.9, SketchPage.GUIDE, n % 4 == 0 ? 65 : 42);
				g.moveTo(x, 0);
				g.lineTo(x, h);
				n++;
			}
			n = 0;
			for (var y: Number = 0; y <= h + 0.1; y += SketchPage.GRID) {
				g.lineStyle(n % 4 == 0 ? 1.2 : 0.9, SketchPage.GUIDE, n % 4 == 0 ? 65 : 42);
				g.moveTo(0, y);
				g.lineTo(w, y);
				n++;
			}
		}
		if (mirrorOn) {
			g.lineStyle(1, SketchPage.GUIDE, 55);
			for (var d: Number = 0; d < h; d += 10) {
				g.moveTo(w / 2, d);
				g.lineTo(w / 2, Math.min(h, d + 5));
			}
		}
	}
}
