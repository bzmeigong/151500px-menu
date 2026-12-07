using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows;
using System.Windows.Media;

// Shape complete cells so ligatures, combining marks and font fallback survive
// export. Return normalized vector outlines, independent of PDF page DPI.
static class TableGlyphs
{
    static string Number(double value) { return value.ToString("0.#####", CultureInfo.InvariantCulture); }
    static string XY(Point p) { return Number(p.X) + " " + Number(p.Y); }

    static string Outline(string value, Typeface face)
    {
        var text = new FormattedText(value, CultureInfo.GetCultureInfo("zh-CN"),
            FlowDirection.LeftToRight, face, 100, Brushes.Black, 1.0);
        var geometry = text.BuildGeometry(new Point());
        var bounds = geometry.Bounds;
        if (bounds.IsEmpty) throw new InvalidDataException("所选字体无法导出这个单元格的矢量轮廓（例如彩色表情）");
        // WPF canonicalizes glyph contours to lines and cubic Beziers.
        var path = geometry.GetOutlinedPathGeometry(.02, ToleranceType.Absolute);
        var content = new StringBuilder();
        foreach (var figure in path.Figures) {
            content.AppendLine(XY(figure.StartPoint) + " m");
            foreach (var segment in figure.Segments) {
                var line = segment as LineSegment;
                var lines = segment as PolyLineSegment;
                var cubic = segment as BezierSegment;
                var curves = segment as PolyBezierSegment;
                if (line != null) content.AppendLine(XY(line.Point) + " l");
                else if (lines != null) foreach (Point p in lines.Points) content.AppendLine(XY(p) + " l");
                else if (cubic != null) content.AppendLine(XY(cubic.Point1)+" "+XY(cubic.Point2)+" "+XY(cubic.Point3)+" c");
                else if (curves != null) {
                    for (int i=0; i<curves.Points.Count; i+=3)
                        content.AppendLine(XY(curves.Points[i])+" "+XY(curves.Points[i+1])+" "+XY(curves.Points[i+2])+" c");
                } else throw new InvalidDataException("无法导出字形曲线");
            }
            if (figure.IsClosed) content.AppendLine("h");
        }
        content.AppendLine(path.FillRule==FillRule.EvenOdd ? "f*" : "f");
        return "{\"bounds\":["+Number(bounds.X)+","+Number(bounds.Y)+","+Number(bounds.Width)+","+Number(bounds.Height)+
            "],\"baseline\":"+Number(text.Baseline)+",\"advance\":"+Number(text.WidthIncludingTrailingWhitespace)+
            ",\"path\":\""+content.ToString().Replace("\r","").Replace("\n","\\n")+"\"}";
    }

    public sealed class Request
    {
        public string family { get; set; }
        public string[] cells { get; set; }
    }

    static int Shape(string[] cells, string family, List<string> records, bool bold = false)
    {
        if (cells==null || cells.Length>96 || (family!=null && (family.Length==0 || family.Length>256))) return 2;
        var name = family ?? "Microsoft YaHei";
        var face = bold ? new Typeface(new FontFamily(name),FontStyles.Normal,FontWeights.Bold,FontStretches.Normal)
                        : new Typeface(name);
        GlyphTypeface glyphFace = null;
        if ((family!=null || bold) && !face.TryGetGlyphTypeface(out glyphFace)) return 3;
        if (family!=null && !new List<string>(glyphFace.Win32FamilyNames.Values).Contains(family)) return 3;
        if (bold && glyphFace.Weight.ToOpenTypeWeight()<FontWeights.Bold.ToOpenTypeWeight() &&
            (glyphFace.StyleSimulations & StyleSimulations.BoldSimulation)==0) return 3;
        int bytes=0;
        foreach (var cell in cells) {
            if (cell==null || cell.Length>(family==null?256:2048)) return 2;
            if (family!=null) {
                for (int i=0; i<cell.Length; i++) {
                    int codepoint=char.IsHighSurrogate(cell[i]) ? char.ConvertToUtf32(cell,i) : cell[i];
                    if (codepoint>0xffff) i++;
                    if (codepoint==0x200b || codepoint==0x200c || codepoint==0x200d || codepoint==0xfeff) continue;
                    ushort index;
                    if (!glyphFace.CharacterToGlyphMap.TryGetValue(codepoint,out index) || index==0) return 3;
                }
            }
            string record = Outline(cell,face);
            bytes+=record.Length;
            if (bytes>32*1024*1024) throw new InvalidDataException("表格轮廓超出大小限制");
            records.Add(record);
        }
        return 0;
    }

    public static int Run(string textFamily)
    {
        try {
            using (var input = new StreamReader(Console.OpenStandardInput(), new UTF8Encoding(false, true)))
            using (var output = new StreamWriter(Console.OpenStandardOutput(), new UTF8Encoding(false))) {
                var json = new JavaScriptSerializer { MaxJsonLength=16777216 };
                var records = new List<string>();
                int status=Shape(json.Deserialize<string[]>(input.ReadToEnd()),textFamily,records);
                if (status!=0) return status;
                foreach (var record in records) output.WriteLine(record);
                return 0;
            }
        } catch (Exception error) {
            using (var errors = new StreamWriter(Console.OpenStandardError(), new UTF8Encoding(false)))
                errors.WriteLine(error.Message);
            return 1;
        }
    }

    public static int RunDaemon()
    {
        using (var input = new StreamReader(Console.OpenStandardInput(),new UTF8Encoding(false,true)))
        using (var output = new StreamWriter(Console.OpenStandardOutput(),new UTF8Encoding(false))) {
            var json = new JavaScriptSerializer { MaxJsonLength=16777216 };
            output.AutoFlush=true;
            while (true) {
                var pending = Task.Run(() => input.ReadLine());
                if (!pending.Wait(TimeSpan.FromSeconds(60)) || pending.Result==null) return 0;
                try {
                    var fields=json.Deserialize<Dictionary<string,object>>(pending.Result);
                    object weight=null;
                    if (fields==null || fields.TryGetValue("bold",out weight) && !(weight is bool)) {
                        output.WriteLine("{\"status\":2,\"message\":\"表格字重无效\"}");
                        continue;
                    }
                    var bold=weight is bool && (bool)weight;
                    fields.Remove("bold");
                    var request=json.ConvertToType<Request>(fields);
                    var records=new List<string>();
                    int status=Shape(request.cells,request.family,records,bold);
                    if (status==0)
                        output.WriteLine("{\"status\":0,"+(bold?"\"bold\":true,":"")+"\"outlines\":["+String.Join(",",records)+"]}");
                    else
                        output.WriteLine("{\"status\":"+status+",\"message\":\"表格字形请求或字体无效\"}");
                } catch (Exception failure) {
                    output.WriteLine("{\"status\":1,\"message\":"+json.Serialize(failure.Message)+"}");
                }
            }
        }
    }
}
