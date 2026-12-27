using System;
using System.IO;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Markup;
class Icon {
 [STAThread] static void Main(string[] args){
  var root=(FrameworkElement)XamlReader.Parse(File.ReadAllText(args[0]));
  using(var icon=new MemoryStream())using(var w=new BinaryWriter(icon)){
   int[] sizes={16,24,32,48,64,128,256};
   w.Write((short)0);w.Write((short)1);w.Write((short)sizes.Length);
   int pos=6+16*sizes.Length;
   foreach(int n in sizes){
    root.Measure(new Size(n,n));root.Arrange(new Rect(0,0,n,n));root.UpdateLayout();
    var bmp=new RenderTargetBitmap(n,n,96,96,PixelFormats.Pbgra32);
    var visual=new DrawingVisual();
    using(var dc=visual.RenderOpen())dc.DrawRectangle(new VisualBrush(root){Stretch=Stretch.Uniform}, null,new Rect(0,0,n,n));
    bmp.Render(visual);
    var enc=new PngBitmapEncoder(); enc.Frames.Add(BitmapFrame.Create(bmp));
    using(var ms=new MemoryStream()){
     enc.Save(ms);var data=ms.ToArray();
     w.Write((byte)n);w.Write((byte)n);w.Write((short)0);w.Write((short)1);w.Write((short)32);w.Write(data.Length);w.Write(pos);
     long here=w.BaseStream.Position;w.Seek(pos,SeekOrigin.Begin);w.Write(data);w.Seek((int)here,SeekOrigin.Begin);pos+=data.Length;
    }
   }
   w.Flush();icon.WriteTo(Console.OpenStandardOutput());
  }
 }
}
