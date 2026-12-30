/******************************************************************************
 * ed25519.c ---- check an Ed25519 signature
 *
 * The calculation is TweetNaCl, version 20140427, by Daniel J. Bernstein and
 * others, public domain: https://tweetnacl.cr.yp.to/20140427/tweetnacl.c
 * (SHA-256 02e65bc3013ff2168983365e55906bc783c4c7e0a60d8100f17bb303a17175c4)
 * Changed for LibreVentoy: only the parts that check a signature, longer names,
 * and SHA-512 from isocheck.c. ed25519_fits is new, and also refuses an S that is
 * too large (RFC 8032, 5.1.7).
 *
 * pgpcheck.c includes this file.
 */
typedef long long i64;
typedef i64 ed_field[16];

static const ed_field
  ed_0 = {0},
  ed_1 = {1},
  ed_d = {0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070, 0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203},
  ed_d2 = {0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0, 0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406},
  ed_x = {0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c, 0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169},
  ed_y = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666},
  ed_i = {0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43, 0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};

static void ed_set(ed_field r, const ed_field a)
{
  int i;
  for (i = 0; i < 16; ++i) r[i]=a[i];
}

static void ed_car(ed_field o)
{
  int i;
  i64 c;
  for (i = 0; i < 16; ++i) {
    o[i]+=(1LL<<16);
    c=o[i]>>16;
    o[(i+1)*(i<15)]+=c-1+37*(c-1)*(i==15);
    o[i]-=c*65536;
  }
}

static void ed_sel(ed_field p,ed_field q,int b)
{
  i64 t,i,c=~(b-1);
  for (i = 0; i < 16; ++i) {
    t= c&(p[i]^q[i]);
    p[i]^=t;
    q[i]^=t;
  }
}

static void ed_pack(u8 *o,const ed_field n)
{
  int i,j,b;
  ed_field m,t;
  for (i = 0; i < 16; ++i) t[i]=n[i];
  ed_car(t);
  ed_car(t);
  ed_car(t);
  for (j = 0; j < 2; ++j) {
    m[0]=t[0]-0xffed;
    for(i=1;i<15;i++) {
      m[i]=t[i]-0xffff-((m[i-1]>>16)&1);
      m[i-1]&=0xffff;
    }
    m[15]=t[15]-0x7fff-((m[14]>>16)&1);
    b=(m[15]>>16)&1;
    m[14]&=0xffff;
    ed_sel(t,m,1-b);
  }
  for (i = 0; i < 16; ++i) {
    o[2*i]=t[i]&0xff;
    o[2*i+1]=(t[i]>>8)&0xff;
  }
}

static int ed_neq(const ed_field a, const ed_field b)
{
  u8 c[32],d[32];
  ed_pack(c,a);
  ed_pack(d,b);
  return memcmp(c,d,32) != 0;
}

static u8 ed_par(const ed_field a)
{
  u8 d[32];
  ed_pack(d,a);
  return d[0]&1;
}

static void ed_unpack(ed_field o, const u8 *n)
{
  int i;
  for (i = 0; i < 16; ++i) o[i]=n[2*i]+((i64)n[2*i+1]<<8);
  o[15]&=0x7fff;
}

static void ed_plus(ed_field o,const ed_field a,const ed_field b)
{
  int i;
  for (i = 0; i < 16; ++i) o[i]=a[i]+b[i];
}

static void ed_minus(ed_field o,const ed_field a,const ed_field b)
{
  int i;
  for (i = 0; i < 16; ++i) o[i]=a[i]-b[i];
}

static void ed_mul(ed_field o,const ed_field a,const ed_field b)
{
  i64 i,j,t[31];
  for (i = 0; i < 31; ++i) t[i]=0;
  for (i = 0; i < 16; ++i) for (j = 0; j < 16; ++j) t[i+j]+=a[i]*b[j];
  for (i = 0; i < 15; ++i) t[i]+=38*t[i+16];
  for (i = 0; i < 16; ++i) o[i]=t[i];
  ed_car(o);
  ed_car(o);
}

static void ed_square(ed_field o,const ed_field a)
{
  ed_mul(o,a,a);
}

static void ed_inv(ed_field o,const ed_field i)
{
  ed_field c;
  int a;
  for (a = 0; a < 16; ++a) c[a]=i[a];
  for(a=253;a>=0;a--) {
    ed_square(c,c);
    if(a!=2&&a!=4) ed_mul(c,c,i);
  }
  for (a = 0; a < 16; ++a) o[a]=c[a];
}

static void ed_pow2523(ed_field o,const ed_field i)
{
  ed_field c;
  int a;
  for (a = 0; a < 16; ++a) c[a]=i[a];
  for(a=250;a>=0;a--) {
    ed_square(c,c);
    if(a!=1) ed_mul(c,c,i);
  }
  for (a = 0; a < 16; ++a) o[a]=c[a];
}

static void ed_add(ed_field p[4],ed_field q[4])
{
  ed_field a,b,c,d,t,e,f,g,h;
  
  ed_minus(a, p[1], p[0]);
  ed_minus(t, q[1], q[0]);
  ed_mul(a, a, t);
  ed_plus(b, p[0], p[1]);
  ed_plus(t, q[0], q[1]);
  ed_mul(b, b, t);
  ed_mul(c, p[3], q[3]);
  ed_mul(c, c, ed_d2);
  ed_mul(d, p[2], q[2]);
  ed_plus(d, d, d);
  ed_minus(e, b, a);
  ed_minus(f, d, c);
  ed_plus(g, d, c);
  ed_plus(h, b, a);

  ed_mul(p[0], e, f);
  ed_mul(p[1], h, g);
  ed_mul(p[2], g, f);
  ed_mul(p[3], e, h);
}

static void ed_cswap(ed_field p[4],ed_field q[4],u8 b)
{
  int i;
  for (i = 0; i < 4; ++i)
    ed_sel(p[i],q[i],b);
}

static void ed_pack_point(u8 *r,ed_field p[4])
{
  ed_field tx, ty, zi;
  ed_inv(zi, p[2]); 
  ed_mul(tx, p[0], zi);
  ed_mul(ty, p[1], zi);
  ed_pack(r, ty);
  r[31] ^= ed_par(tx) << 7;
}

static void ed_scalarmult(ed_field p[4],ed_field q[4],const u8 *s)
{
  int i;
  ed_set(p[0],ed_0);
  ed_set(p[1],ed_1);
  ed_set(p[2],ed_1);
  ed_set(p[3],ed_0);
  for (i = 255;i >= 0;--i) {
    int b = (s[i/8]>>(i&7))&1;
    ed_cswap(p,q,b);
    ed_add(q,p);
    ed_add(p,p);
    ed_cswap(p,q,b);
  }
}

static void ed_scalarbase(ed_field p[4],const u8 *s)
{
  ed_field q[4];
  ed_set(q[0],ed_x);
  ed_set(q[1],ed_y);
  ed_set(q[2],ed_1);
  ed_mul(q[3],ed_x,ed_y);
  ed_scalarmult(p,q,s);
}

static const i64 ed_l[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};

static void ed_modL(u8 *r,i64 x[64])
{
  i64 carry,i,j;
  for (i = 63;i >= 32;--i) {
    carry = 0;
    for (j = i - 32;j < i - 12;++j) {
      x[j] += carry - 16 * x[i] * ed_l[j - (i - 32)];
      carry = (x[j] + 128) >> 8;
      x[j] -= carry * 256;
    }
    x[j] += carry;
    x[i] = 0;
  }
  carry = 0;
  for (j = 0; j < 32; ++j) {
    x[j] += carry - (x[31] >> 4) * ed_l[j];
    carry = x[j] >> 8;
    x[j] &= 255;
  }
  for (j = 0; j < 32; ++j) x[j] -= carry * ed_l[j];
  for (i = 0; i < 32; ++i) {
    x[i+1] += x[i] >> 8;
    r[i] = x[i] & 255;
  }
}

static void ed_reduce(u8 *r)
{
  i64 x[64],i;
  for (i = 0; i < 64; ++i) x[i] = r[i];
  for (i = 0; i < 64; ++i) r[i] = 0;
  ed_modL(r,x);
}

static int ed_unpackneg(ed_field r[4],const u8 p[32])
{
  ed_field t, chk, num, den, den2, den4, den6;
  ed_set(r[2],ed_1);
  ed_unpack(r[1],p);
  ed_square(num,r[1]);
  ed_mul(den,num,ed_d);
  ed_minus(num,num,r[2]);
  ed_plus(den,r[2],den);

  ed_square(den2,den);
  ed_square(den4,den2);
  ed_mul(den6,den4,den2);
  ed_mul(t,den6,num);
  ed_mul(t,t,den);

  ed_pow2523(t,t);
  ed_mul(t,t,num);
  ed_mul(t,t,den);
  ed_mul(t,t,den);
  ed_mul(r[0],t,den);

  ed_square(chk,r[0]);
  ed_mul(chk,chk,den);
  if (ed_neq(chk, num)) ed_mul(r[0],r[0],ed_i);

  ed_square(chk,r[0]);
  ed_mul(chk,chk,den);
  if (ed_neq(chk, num)) return -1;

  if (ed_par(r[0]) == (p[31]>>7)) ed_minus(r[0],ed_0,r[0]);

  ed_mul(r[3],r[0],r[1]);
  return 0;
}

/* 1 if sig (64 bytes) is the signature of the message with this key (32 bytes) */
static int ed25519_fits(const u8 *sig, const u8 *key, const u8 *message, u32 len)
{
  u8 t[32],h[64];
  ed_field p[4],q[4];
  hash512_ctx c;
  int i;

  for (i = 31; i > 0 && sig[32 + i] == ed_l[i]; --i) {
  }
  if (sig[32 + i] >= ed_l[i]) return 0;
  if (ed_unpackneg(q,key)) return 0;

  hash512_init(&c);
  hash512_add(&c,sig,32);
  hash512_add(&c,key,32);
  hash512_add(&c,message,len);
  hash512_end(&c,h);
  ed_reduce(h);
  ed_scalarmult(p,q,h);

  ed_scalarbase(q,sig + 32);
  ed_add(p,q);
  ed_pack_point(t,p);
  return memcmp(sig,t,32) == 0;
}
