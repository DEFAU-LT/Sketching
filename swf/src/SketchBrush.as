// Sketching - the brushes and the drawing of a stroke: used by SketchPage (the pages) and SketchPanel
// (the brushes' previews). Everything is vector shapes.
// Copyright (C) 2026 DEFAU7LT. GPL-3.0-or-later (see LICENSE).
class SketchBrush
{
	static var MIN_TAPER: Number = 0.12;

	var brushes: Object;     // id -> brush (with its shape parsed: cmds)
	var firstBrush: Object;
	var rng: Number = 1;     // the seeded randomness (Park-Miller)
	var nameCount: Number = 0;
	var liveCarry: Number = 0;  // stamps: the distance to the next one (a stroke drawn in parts)

	function SketchBrush()
	{
		brushes = {};
	}

	// --- brushes ---------------------------------------------------------------------------------------
	function SetBrushes(list: Array): Void
	{
		brushes = {};
		firstBrush = undefined;
		for (var i: Number = 0; i < list.length; i++) {
			var b: Object = list[i];
			// several shapes, | between them: each stamp takes one at random (trees that are not all alike)
			b.shapes = [];
			var parts: Array = String(b.shape).split("|");
			for (var k: Number = 0; k < parts.length; k++) {
				var cmds: Array = ParseShape(String(parts[k]));
				if (cmds.length > 0)
					b.shapes.push(cmds);
			}
			brushes[b.id] = b;
			if (firstBrush == undefined)
				firstBrush = b;
		}
	}

	function BrushOf(id: String): Object
	{
		var b: Object = brushes[id];
		if (b == undefined)
			b = firstBrush;
		if (b == undefined)
			b = { kind: "pen", thin: 0, taperStart: 0, taperEnd: 0, strands: 1, jitter: 0, grain: 0, spacing: 1, scatter: 0, sizeJitter: 0, angleJitter: 0,
				alphaJitter: 0, follow: false, outline: false, shapes: [] };
		return b;
	}

	// "M x y L x y Q cx cy x y Z" -> [["M", x, y], ...]
	function ParseShape(text: String): Array
	{
		var out: Array = [];
		if (text == undefined || text == "" || text == "undefined")
			return out;
		var parts: Array = text.split(",").join(" ").split(" ");
		var tokensList: Array = [];
		for (var i: Number = 0; i < parts.length; i++)
			if (parts[i] != "")
				tokensList.push(parts[i]);
		var k: Number = 0;
		while (k < tokensList.length) {
			var c: String = String(tokensList[k]).toUpperCase();
			k++;
			if (c == "M" || c == "L") {
				out.push([c, Number(tokensList[k]), Number(tokensList[k + 1])]);
				k += 2;
			} else if (c == "Q") {
				out.push([c, Number(tokensList[k]), Number(tokensList[k + 1]), Number(tokensList[k + 2]), Number(tokensList[k + 3])]);
				k += 4;
			} else if (c == "Z") {
				out.push(["Z"]);
			}
		}
		return out;
	}

	// --- randomness (the same for a stroke every time it is drawn) -------------------------------
	function Seed(n: Number): Void
	{
		rng = Math.floor(Math.abs(n)) % 2147483646 + 1;
	}

	function Rand(): Number
	{
		rng = (rng * 16807) % 2147483647;
		return (rng - 1) / 2147483646;
	}

	// --- a stroke --------------------------------------------------------------------------------------
	function DrawStroke(target: MovieClip, s: Object, w: Number, h: Number): Void
	{
		var b: Object = BrushOf(s.b);
		var xs: Array = [], ys: Array = [], ws: Array = [];
		var p: Array = s.p;
		var kind: Number = s.k;
		if (kind == 0 || p.length < 6) {
			for (var i: Number = 0; i + 2 < p.length; i += 3) {
				xs.push(p[i] * w);
				ys.push(p[i + 1] * h);
				ws.push(p[i + 2]);
			}
		} else {
			Outline(kind, p[0] * w, p[1] * h, p[p.length - 3] * w, p[p.length - 2] * h, xs, ys, ws);
		}
		if (xs.length == 0)
			return;
		var mc: MovieClip = target;
		var alpha: Number = s.o != undefined ? s.o : 1;
		if (alpha < 0.98) {
			// see-through: drawn whole, then faded as one (no darker joins)
			mc = target.createEmptyMovieClip("s" + (nameCount++), target.getNextHighestDepth());
			mc._alpha = alpha * 100;
			mc.blendMode = b.blend == "multiply" ? "multiply" : "layer";
			alpha = 1;
		} else if (b.blend == "multiply") {
			mc = target.createEmptyMovieClip("s" + (nameCount++), target.getNextHighestDepth());
			mc.blendMode = "multiply";
		}
		if (s.f && kind >= 2) {
			mc.lineStyle(0, 0, 0);
			mc.beginFill(s.c, alpha * 100);
			mc.moveTo(xs[0], ys[0]);
			for (var j: Number = 1; j < xs.length; j++)
				mc.lineTo(xs[j], ys[j]);
			mc.endFill();
		}
		if (kind >= 2) {
			// a closed shape: no taper (its line would thin where it starts and ends, at a corner)
			var even: Object = {};
			for (var key: String in b)
				even[key] = b[key];
			even.taperStart = 0;
			even.taperEnd = 0;
			b = even;
		}
		Seed(s.seed);
		Paint(mc, b, xs, ys, ws, s.s, s.c, alpha, 0, true, true);
	}

	// a shape's outline (page pixels)
	function Outline(kind: Number, ax: Number, ay: Number, bx: Number, by: Number, xs: Array, ys: Array, ws: Array): Void
	{
		if (kind == 1) {
			xs.push(ax);
			xs.push(bx);
			ys.push(ay);
			ys.push(by);
			ws.push(1);
			ws.push(1);
		} else if (kind == 2) {
			// each side in short steps: the pen bends its line through midpoints, so a side with only its
			// corners became a curve (the corners stay sharp to a pixel or two this way)
			var cx: Array = [ax, bx, bx, ax, ax], cy: Array = [ay, ay, by, by, ay];
			xs.push(ax);
			ys.push(ay);
			ws.push(1);
			for (var i: Number = 0; i < 4; i++) {
				var sx: Number = cx[i + 1] - cx[i], sy: Number = cy[i + 1] - cy[i];
				var steps: Number = Math.max(2, Math.ceil(Math.sqrt(sx * sx + sy * sy) / 3));
				for (var j: Number = 1; j <= steps; j++) {
					xs.push(cx[i] + sx * j / steps);
					ys.push(cy[i] + sy * j / steps);
					ws.push(1);
				}
			}
		} else {
			var mx: Number = (ax + bx) / 2, my: Number = (ay + by) / 2, rx: Number = Math.abs(bx - ax) / 2, ry: Number = Math.abs(by - ay) / 2;
			for (var k: Number = 0; k <= 64; k++) {
				var t: Number = k / 64 * Math.PI * 2;
				xs.push(mx + rx * Math.cos(t));
				ys.push(my + ry * Math.sin(t));
				ws.push(1);
			}
		}
	}

	// draws points a_from.. of a stroke with its brush (bFirst: the stroke starts here; bLast: it ends)
	function Paint(mc: MovieClip, b: Object, xs: Array, ys: Array, ws: Array, size: Number, color: Number, alpha: Number, from: Number, bFirst: Boolean,
		bLast: Boolean): Void
	{
		var kind: String = String(b.kind);
		if (kind == "stamp" || kind == "image")
			Stamps(mc, b, xs, ys, ws, size, color, alpha, from, bFirst);
		else if (kind == "pencil" || kind == "charcoal")
			Strands(mc, b, xs, ys, ws, size, color, alpha, from, kind == "charcoal");
		else
			Pen(mc, b, xs, ys, ws, size, color, alpha, from, bLast);
	}

	// pen / marker: one line, wider and thinner along it (smoothed with curves)
	function Pen(mc: MovieClip, b: Object, xs: Array, ys: Array, ws: Array, size: Number, color: Number, alpha: Number, from: Number, bLast: Boolean): Void
	{
		var n: Number = xs.length;
		if (n == 1 || (n == 2 && from == 0 && Math.abs(xs[0] - xs[1]) + Math.abs(ys[0] - ys[1]) < 0.5)) {
			// a dot
			mc.lineStyle(Math.max(0.5, size * ws[0]), color, alpha * 100);
			mc.moveTo(xs[0], ys[0]);
			mc.lineTo(xs[0] + 0.15, ys[0]);
			return;
		}
		// lengths along the stroke, for the taper
		var len: Array = [0];
		for (var i: Number = 1; i < n; i++)
			len.push(len[i - 1] + Math.sqrt((xs[i] - xs[i - 1]) * (xs[i] - xs[i - 1]) + (ys[i] - ys[i - 1]) * (ys[i] - ys[i - 1])));
		var total: Number = len[n - 1];
		var ts: Number = Math.min(b.taperStart * size * 4, total / 2);
		var te: Number = bLast ? Math.min(b.taperEnd * size * 4, total / 2) : 0;
		var start: Number = Math.max(1, from);
		for (var k: Number = start; k < n; k++) {
			var t: Number = 1;
			if (ts > 0 && len[k] < ts)
				t = Math.max(SketchBrush.MIN_TAPER, len[k] / ts);
			if (te > 0 && total - len[k] < te)
				t = Math.min(t, Math.max(SketchBrush.MIN_TAPER, (total - len[k]) / te));
			mc.lineStyle(Math.max(0.3, size * ws[k] * t), color, alpha * 100);
			// from the middle of the last segment, bent through the last point, to the middle of this one
			var ax: Number = k > 1 ? (xs[k - 2] + xs[k - 1]) / 2 : xs[k - 1];
			var ay: Number = k > 1 ? (ys[k - 2] + ys[k - 1]) / 2 : ys[k - 1];
			var bx: Number = k < n - 1 || !bLast ? (xs[k - 1] + xs[k]) / 2 : xs[k];
			var by: Number = k < n - 1 || !bLast ? (ys[k - 1] + ys[k]) / 2 : ys[k];
			mc.moveTo(ax, ay);
			if (k > 1)
				mc.curveTo(xs[k - 1], ys[k - 1], bx, by);
			else
				mc.lineTo(bx, by);
			if (k == n - 1 && bLast && k > 1) {
				mc.moveTo(bx, by);
				mc.lineTo(xs[k], ys[k]);
			}
		}
	}

	// pencil / charcoal: several thin lines that wander a little, their ink uneven (grain)
	function Strands(mc: MovieClip, b: Object, xs: Array, ys: Array, ws: Array, size: Number, color: Number, alpha: Number, from: Number,
		bCharcoal: Boolean): Void
	{
		var n: Number = xs.length;
		var strands: Number = Math.max(1, b.strands);
		var jitter: Number = b.jitter;
		var start: Number = Math.max(1, from);
		if (n == 1) {
			mc.lineStyle(Math.max(0.6, size * 0.5), color, alpha * 80);
			mc.moveTo(xs[0], ys[0]);
			mc.lineTo(xs[0] + 0.15, ys[0]);
			return;
		}
		for (var j: Number = 0; j < strands; j++) {
			// each strand: its own place across the line, width and ink
			var across: Number = bCharcoal ? (Rand() - 0.5) * size : (Rand() - 0.5) * jitter;
			var width: Number = bCharcoal ? Math.max(0.5, size * 0.22) : Math.max(0.5, size * 0.55);
			var ink: Number = alpha * (bCharcoal ? 0.25 + 0.5 * Rand() : 1 - b.grain * Rand() * 0.6) * 100;
			for (var k: Number = start; k < n; k++) {
				var dx: Number = xs[k] - xs[k - 1], dy: Number = ys[k] - ys[k - 1];
				var d: Number = Math.sqrt(dx * dx + dy * dy);
				var nx: Number = d > 0 ? -dy / d : 0, ny: Number = d > 0 ? dx / d : 0;
				var wob: Number = (Rand() - 0.5) * jitter;
				var a: Number = ink * (1 - b.grain * 0.5 * Rand());
				mc.lineStyle(width * ws[k], color, a);
				mc.moveTo(xs[k - 1] + nx * (across + wob), ys[k - 1] + ny * (across + wob));
				wob = (Rand() - 0.5) * jitter;
				mc.lineTo(xs[k] + nx * (across + wob), ys[k] + ny * (across + wob));
			}
		}
	}

	// stamps along the stroke: shapes (leaves, grass, trees...) or pictures, spaced, scattered, turned
	function Stamps(mc: MovieClip, b: Object, xs: Array, ys: Array, ws: Array, size: Number, color: Number, alpha: Number, from: Number,
		bFirst: Boolean): Void
	{
		var n: Number = xs.length;
		var spacing: Number = Math.max(1, b.spacing * size);
		if (from == 0 && bFirst) {
			StampAt(mc, b, xs[0], ys[0], 0, ws[0], size, color, alpha);
			liveCarry = 0;
		}
		var carry: Number = from == 0 ? 0 : liveCarry;
		for (var k: Number = Math.max(1, from); k < n; k++) {
			var dx: Number = xs[k] - xs[k - 1], dy: Number = ys[k] - ys[k - 1];
			var d: Number = Math.sqrt(dx * dx + dy * dy);
			if (d <= 0)
				continue;
			var angle: Number = Math.atan2(dy, dx);
			var at: Number = spacing - carry;
			while (at <= d) {
				var f: Number = at / d;
				StampAt(mc, b, xs[k - 1] + dx * f, ys[k - 1] + dy * f, angle, ws[k - 1] + (ws[k] - ws[k - 1]) * f, size, color, alpha);
				at += spacing;
			}
			carry = d - (at - spacing);
		}
		liveCarry = carry;
	}

	function StampAt(mc: MovieClip, b: Object, x: Number, y: Number, angle: Number, w: Number, size: Number, color: Number, alpha: Number): Void
	{
		var s: Number = size * w * (1 - b.sizeJitter * Rand());
		var turn: Number = (b.follow ? angle : 0) + (Rand() - 0.5) * b.angleJitter * Math.PI / 180;
		var off: Number = (Rand() - 0.5) * 2 * b.scatter * size;
		x += -Math.sin(angle) * off;
		y += Math.cos(angle) * off;
		var a: Number = alpha * (1 - b.alphaJitter * Rand()) * 100;
		if (b.kind == "image") {
			ImageStamp(mc, b, x, y, turn, s, color, a);
			return;
		}
		var cos: Number = Math.cos(turn), sin: Number = Math.sin(turn);
		var shapes: Array = b.shapes;
		var cmds: Array = shapes != undefined && shapes.length > 0 ? shapes[Math.floor(Rand() * shapes.length) % shapes.length] : [];
		if (b.outline)
			mc.lineStyle(Math.max(0.5, s * 0.08), color, a);
		else {
			mc.lineStyle(0, 0, 0);
			mc.beginFill(color, a);
		}
		for (var i: Number = 0; i < cmds.length; i++) {
			var c: Array = cmds[i];
			if (c[0] == "M")
				mc.moveTo(x + (c[1] * cos - c[2] * sin) * s, y + (c[1] * sin + c[2] * cos) * s);
			else if (c[0] == "L")
				mc.lineTo(x + (c[1] * cos - c[2] * sin) * s, y + (c[1] * sin + c[2] * cos) * s);
			else if (c[0] == "Q")
				mc.curveTo(x + (c[1] * cos - c[2] * sin) * s, y + (c[1] * sin + c[2] * cos) * s, x + (c[3] * cos - c[4] * sin) * s,
					y + (c[3] * sin + c[4] * cos) * s);
		}
		if (!b.outline)
			mc.endFill();
	}

	// a picture stamp: the picture (white on clear, the converter's tips) tinted with the colour
	function ImageStamp(mc: MovieClip, b: Object, x: Number, y: Number, turn: Number, s: Number, color: Number, a: Number): Void
	{
		var outer: MovieClip = mc.createEmptyMovieClip("i" + (nameCount++), mc.getNextHighestDepth());
		outer._x = x;
		outer._y = y;
		outer._rotation = turn * 180 / Math.PI;
		outer._alpha = a;
		var inner: MovieClip = outer.createEmptyMovieClip("pic", 1);
		var tint: Color = new Color(outer);
		tint.setTransform({ ra: 0, rb: (color >> 16) & 0xFF, ga: 0, gb: (color >> 8) & 0xFF, ba: 0, bb: color & 0xFF, aa: 100, ab: 0 });
		var loader: MovieClipLoader = new MovieClipLoader();
		var listener: Object = {};
		listener.onLoadInit = function(target: MovieClip): Void {
			var k: Number = target._width > 0 ? s / Math.max(target._width, target._height) : 1;
			target._xscale = target._yscale = k * 100;
			target._x = -target._width / 2;
			target._y = -target._height / 2;
		};
		loader.addListener(listener);
		loader.loadClip(String(b.src), inner);
	}

	function Circle(mc: MovieClip, x: Number, y: Number, r: Number): Void
	{
		var k: Number = r * 0.4142, d: Number = r * 0.7071;
		mc.moveTo(x + r, y);
		mc.curveTo(x + r, y + k, x + d, y + d);
		mc.curveTo(x + k, y + r, x, y + r);
		mc.curveTo(x - k, y + r, x - d, y + d);
		mc.curveTo(x - r, y + k, x - r, y);
		mc.curveTo(x - r, y - k, x - d, y - d);
		mc.curveTo(x - k, y - r, x, y - r);
		mc.curveTo(x + k, y - r, x + d, y - d);
		mc.curveTo(x + r, y - k, x + r, y);
	}
}
