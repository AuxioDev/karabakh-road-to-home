# JPG/PNG -> PNG for raylib (its JPG loader is off). -Size: output side. -Soldier ally|enemy: recolour the soldier palette.
# powershell -NoProfile -ExecutionPolicy Bypass -File convert_images.ps1 -In a.jpg -Out b.png -Size 512 [-Soldier ally] [-Mul 1,1,1]
param([string]$In, [string]$Out, [int]$Size = 512, [string]$Soldier = '', [string]$Mul = '1,1,1')
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Drawing.Drawing2D;
public static class Img {
  static int C(double v){ return v<0?0:v>255?255:(int)(v+.5); }
  public static void Run(string i,string o,int n,string soldier,double[] m){
    using(var src=new Bitmap(i)) using(var d=new Bitmap(n,n,PixelFormat.Format24bppRgb)){
      using(var g=Graphics.FromImage(d)) using(var ia=new ImageAttributes()){
        ia.SetWrapMode(WrapMode.Tile);                     // keeps tileable edges seamless
        g.InterpolationMode = soldier!="" ? InterpolationMode.NearestNeighbor : InterpolationMode.HighQualityBicubic;
        g.PixelOffsetMode=PixelOffsetMode.Half;
        g.DrawImage(src,new Rectangle(0,0,n,n),0,0,src.Width,src.Height,GraphicsUnit.Pixel,ia);
      }
      bool sol=soldier!=""; 
      if(soldier=="ally") m=new double[]{.62,.71,.57}; if(soldier=="enemy") m=new double[]{1.0,.91,.77};
      for(int y=0;y<n;y++)for(int x=0;x<n;x++){
        var c=d.GetPixel(x,y); Color k;
        if(sol){
          if(Math.Abs(c.R-0xe8)<6&&Math.Abs(c.G-0xbe)<6&&Math.Abs(c.B-0xac)<6) k=Color.FromArgb(0xc9,0x9b,0x7c);      // skin
          else if(c.R>0x80&&c.R<0xa0&&c.B<0x10&&c.G>0x50) k=Color.FromArgb(0x30,0x23,0x1a);                           // brows
          else if(Math.Max(c.R,Math.Max(c.G,c.B))<0x38||Math.Abs(c.R-c.B)<6) k=c;                                     // black and grey kit
          else k=Color.FromArgb(C(c.R*m[0]),C(c.G*m[1]),C(c.B*m[2]));
        } else k=Color.FromArgb(C(c.R*m[0]),C(c.G*m[1]),C(c.B*m[2]));
        d.SetPixel(x,y,k);
      }
      d.Save(o,ImageFormat.Png);
    }
  }
}
'@
[Img]::Run($In, $Out, $Size, $Soldier, [double[]]($Mul -split ',' | % { [double]::Parse($_, [cultureinfo]::InvariantCulture) }))
