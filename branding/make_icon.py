from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
import numpy as np, os, math

from pathlib import Path
OUT=str(Path(__file__).resolve().parent)
os.makedirs(OUT, exist_ok=True)
S=1024

def bg():
    yy,xx=np.mgrid[0:S,0:S].astype(np.float32)
    t=(yy/S)*0.78+(xx/S)*0.22
    top=np.array([13,22,43],np.float32); bot=np.array([3,5,12],np.float32)
    img=top[None,None,:]*(1-t[...,None])+bot[None,None,:]*t[...,None]
    def glow(cx,cy,r,color,power,amp):
        nonlocal img
        d=np.sqrt((xx-cx*S)**2+(yy-cy*S)**2)/(r*S)
        f=np.clip(1-d,0,1)**power*amp
        img=img+np.array(color,np.float32)[None,None,:]*f[...,None]
    glow(0.16,0.10,0.80,(17,101,170),2.6,0.62)
    glow(0.88,0.92,0.80,(104,48,168),2.4,0.55)
    glow(0.48,0.66,0.55,(7,70,82),3.0,0.28)
    # subtle grain to avoid gradient banding
    rng=np.random.default_rng(20261216)
    img=img+rng.normal(0,0.9,img.shape[:2])[...,None]
    img=np.clip(img,0,255)
    return Image.fromarray(img.astype(np.uint8),'RGB').convert('RGBA')

def diagonal_gradient(c1,c2,c3):
    yy,xx=np.mgrid[0:S,0:S].astype(np.float32)
    t=np.clip((xx/S+yy/S)*0.5,0,1)
    o=np.zeros((S,S,3),np.float32)
    t0=np.clip(t*2,0,1)[...,None]; t1=np.clip(t*2-1,0,1)[...,None]
    first=np.array(c1,np.float32)[None,None,:]*(1-t0)+np.array(c2,np.float32)[None,None,:]*t0
    second=np.array(c2,np.float32)[None,None,:]*(1-t1)+np.array(c3,np.float32)[None,None,:]*t1
    o=np.where((t<0.5)[...,None],first,second)
    return Image.fromarray(np.clip(o,0,255).astype(np.uint8),'RGB').convert('RGBA')

def stroke_mask(p1,p2,width):
    m=Image.new('L',(S,S),0); d=ImageDraw.Draw(m)
    d.line([p1,p2],fill=255,width=width)
    r=width//2
    for x,y in (p1,p2):
        d.ellipse([x-r,y-r,x+r,y+r],fill=255)
    # soften just enough for the curves
    return m.filter(ImageFilter.GaussianBlur(1.6))

def shifted(mask, dx, dy):
    out=Image.new('L',(S,S),0)
    out.paste(mask,(dx,dy))
    return out

def draw_x(base):
    p1=(342,178); p2=(682,662); W=188
    m1=stroke_mask(p1,p2,W)
    m2=stroke_mask((S-p1[0],p1[1]),(S-p2[0],p2[1]),W)
    mask=ImageChops.lighter(m1,m2)
    # soft shadow
    shadow=mask.filter(ImageFilter.GaussianBlur(38)).point(lambda v:int(v*0.52))
    sh=Image.new('RGBA',(S,S),(0,0,0,0)); sh.putalpha(shadow)
    base.alpha_composite(sh)
    # ambient colored bloom
    bloom=mask.filter(ImageFilter.GaussianBlur(60)).point(lambda v:int(v*0.20))
    bl=Image.new('RGBA',(S,S),(0,0,0,0)); bl.paste((70,175,255), (0,0,S,S)); bl.putalpha(bloom)
    base.alpha_composite(bl)
    # gradients
    g1=diagonal_gradient((66,224,124),(0,199,190),(85,224,255))
    g2=diagonal_gradient((12,137,255),(96,92,232),(188,90,242))
    for m,g in ((m1,g1),(m2,g2)):
        g=g.copy(); g.putalpha(m)
        base.alpha_composite(g)
    # inner bevel: dark lower-right, light upper-left
    dark_edge=ImageChops.subtract(mask, shifted(mask,-10,-10))
    dl=Image.new('RGBA',(S,S),(4,10,24,0)); dl.putalpha(dark_edge.point(lambda v:int(v*0.42)))
    base.alpha_composite(dl)
    light_edge=ImageChops.subtract(mask, shifted(mask,9,9))
    ll=Image.new('RGBA',(S,S),(255,255,255,0)); ll.putalpha(light_edge.point(lambda v:int(v*0.52)))
    base.alpha_composite(ll)
    # glossy diagonal sheen, clipped to the X
    yy,xx=np.mgrid[0:S,0:S].astype(np.float32)
    d=((xx-365)*0.72+(yy-280)*0.55)/430.0
    sheen=(np.clip(1-d,0,1)**2.4)*150
    sheenImg=Image.fromarray(np.clip(sheen,0,255).astype(np.uint8),'L')
    sheenImg=ImageChops.multiply(sheenImg, mask)
    sheenImg=sheenImg.filter(ImageFilter.GaussianBlur(9))
    sx=Image.new('RGBA',(S,S),(255,255,255,0)); sx.putalpha(sheenImg)
    base.alpha_composite(sx)
    # small specular streak near the top-left tip
    spec=Image.new('RGBA',(S,S),(255,255,255,0)); ds=ImageDraw.Draw(spec)
    ds.ellipse([315,155,485,215], fill=(255,255,255,40))
    spec=spec.filter(ImageFilter.GaussianBlur(13))
    spec.putalpha(ImageChops.multiply(spec.getchannel('A'),mask))
    base.alpha_composite(spec)
    return mask

def font(size, weight):
    f=ImageFont.truetype(str(Path(__file__).resolve().parent / 'Inter.ttf'),size)
    try: f.set_variation_by_name(weight)
    except Exception: pass
    return f

def wordmark(base, text='xpgo', size=176, y=790):
    f=font(size,'ExtraBold')
    bb=f.getbbox(text)
    tw=bb[2]-bb[0]; th=bb[3]-bb[1]
    x=(S-tw)//2-bb[0]
    # soft dark halo and mild top-light
    sh=Image.new('RGBA',(S,S),(0,0,0,0)); ImageDraw.Draw(sh).text((x,y+6),text,font=f,fill=(0,0,0,150))
    sh=sh.filter(ImageFilter.GaussianBlur(14)); base.alpha_composite(sh)
    # white-to-cool gradient text
    mask=Image.new('L',(S,S),0); ImageDraw.Draw(mask).text((x,y),text,font=f,fill=255)
    g=np.zeros((S,S,3),np.float32)
    ty=np.clip((np.mgrid[0:S,0:S][0].astype(np.float32)-y)/max(th,1),0,1)[...,None]
    c1=np.array([255,255,255],np.float32); c2=np.array([191,222,255],np.float32)
    g=c1[None,None,:]*(1-ty)+c2[None,None,:]*ty
    gimg=Image.fromarray(np.clip(g,0,255).astype(np.uint8),'RGB').convert('RGBA')
    gimg.putalpha(mask)
    base.alpha_composite(gimg)

def main():
    base=bg()
    draw_x(base)
    wordmark(base)
    # save master and build assets
    base.save(os.path.join(OUT,'xpgo-icon.png'))
    base.convert('RGB').save(os.path.join(OUT,'xpgo-icon-1024.jpg'), quality=95)
    base.resize((512,512),Image.LANCZOS).convert('RGB').save(os.path.join(OUT,'xpgo-icon-512.png'))
    base.resize((256,256),Image.LANCZOS).convert('RGB').save(os.path.join(OUT,'xpgo-icon-256.jpg'), quality=96)
    # rounded preview for the docs / communicate the final look
    r=Image.new('L',(S,S),0); ImageDraw.Draw(r).rounded_rectangle([0,0,S-1,S-1],radius=228,fill=255)
    p=base.copy(); p.putalpha(r); p.save(os.path.join(OUT,'xpgo-icon-rounded.png'))

if __name__=='__main__':
    main()
