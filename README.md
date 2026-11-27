# KAAN Flight Console

C11 + OpenGL ES 2.0 + EGL ile yazılmış etkileşimli 3B uçuş konsolu demosu.

**Bağımlılık yok.** Yalnızca işletim sisteminin grafik/pencere arayüzleri (EGL, GLESv2, X11) ve libc/libm kullanılır. Gerekenlerin en küçük hâlleri kodun içinde: TrueType okuyucu + SDF font üretici (`tools/bakefont.c`), OBJ okuyucu/yazıcı (`src/obj.c`, `src/models.c`), PNG yazıcı (`src/png.c`), matris matematiği (`src/mathx.h`). Pencere ve çizim yüzeyi tek bir arayüzün (`include/platform.h`) arkasında.

![Overview](docs/overview-side.png)

## Derleme ve çalıştırma (Linux)

Gerekenler: bir C derleyicisi, `make` ve EGL / GLES2 / X11 başlıkları (`libegl-dev`, `libgles2-dev`, `libx11-dev`).

```bash
make                          # build/kaan-console, build/kaan-shots
./build/kaan-console          # 1600x900 pencere, F12 = ekran görüntüsü (shots/)
make shots                    # pencere açmadan tüm ekranların görüntüsü (EGL pbuffer)
```

## Kendi modellerini kullanmak (OBJ)

`assets/<id>.obj` varsa o model kodla üretilenin yerine geçer (`./build/kaan-console <klasör>` ile başka klasör). Kimlikler: `kaan`, `kizilelma`, `anka3`, `akinci`, `tb3`, `tb2`, `aksungur`, `anka`, `simsek`, `kaan2`, `viper1`, `viper2`, `hurjet`. Eksen: +x burun, +y yukarı; boyut otomatik ölçeklenir.

Parçalar `o` / `g` / `usemtl` adlarından seçilir: adında `weapons`, `engine`, `radar`, `fuel` geçenler STATUS'taki bileşenler olur, `prop` pervane, gerisi gövde. Malzeme: `glass`, `dark`, `skin_dark`, `glow` (yoksa gövde boyası). Örnek: `o radar`, `g body.glass`.

Başlangıç noktası olarak mevcut modelleri dışa aktar:

```bash
build/kaan-shots --export-obj assets
```

Tek çözünürlük: 1600×900, pencere boyutu değişmez.

## Kullanım

- **OVERVIEW** (açılış): TOP / SIDE / REAR / HUD. HUD = burun kamerası + F-16 tarzı yeşil seyir HUD'u.
- **STATUS**: genel durum; MÜHİMMAT / MOTOR / RADAR / YAKIT → kamera parçaya gider, gövde röntgen olur, parça vurgulanır.
- **WINGMAN**: ortada KAAN, çevrede 8 İHA/SİHA. Üzerine gel veya ok tuşları = bilgi, tıkla / Enter = kontrol devri. Sol alttaki altıgen KAAN'a döndürür.
- **FLEET**: KAAN ve diğer savaş uçakları aynı sahnede. Listeden ya da sahneden seç; kesikli kare her karede ekrana izdüşümden hesaplanır.
- Kamera: SIDE, REAR, STATUS ve FLEET'te sürükle = döndür, tekerlek = yakınlaş. TOP, HUD ve WINGMAN sabit.
- Klavye: 1–4 modlar, Esc = genele / KAAN'a dön.

Tüm sayılar uydurma demo verisidir.

## Yapı

| Dosya | Ne |
|---|---|
| `include/platform.h` | Platform arayüzü: yüzey oluştur, olay al, swap, zaman |
| `src/platform/egl_context.c` | Ortak EGL kurulumu (pencere veya pbuffer yüzeyi, ES 2.0 bağlamı) |
| `src/platform/platform_x11.c` | Masaüstü arka ucu (Xlib + EGL) |
| `src/platform/platform_headless.c` | Ekransız arka uç (EGL pbuffer, Mesa surfaceless) |
| `src/app.c` | Modlar, kamera, menüler, panel, HUD, petek, filo — yalnızca GLES 2.0 |
| `src/scene.c` | Gökyüzü, kayan arazi, uçak çizimi, röntgen, ikonlar |
| `src/ui2d.c` | 2B çizim: kenar yumuşatmalı çizgi, dolgu, SDF metin |
| `src/models.c`, `src/geom.c` | Kodla üretilen uçak modelleri |
| `src/data.c` | Filo verisi ve sahte telemetri |
| `src/obj.c` | Minimal OBJ okuyucu (v, vn, f; çokgenler üçgenlenir; negatif indisler) |
| `src/png.c` | Minimal PNG yazıcı (sıkıştırmasız deflate blokları) |
| `src/font_data.h` | Gömülü SDF font atlası (`tools/bakefont.c` ile NotoSans-Bold'dan üretildi) |

## Başka platforma taşımak

`app.c` ve diğer çekirdek dosyalar pencere sistemini bilmez; yalnızca GLES 2.0 çağırır. Yeni platform = `platform.h`'deki beş fonksiyonu uygulayan tek bir dosya (`platform_create`, `platform_poll_event`, `platform_swap`, `platform_time`, `platform_destroy`). Yerel pencereyi oluşturup `egl_context_create()`'e verin; girdileri `PlatformEvent`'e çevirin. Örnek: Wayland (`wl_egl_window`), DRM/KMS (`gbm_surface`), Android (`ANativeWindow`). Dokunmatik iki parmak yakınlaştırma için olay modelinde `pointer` alanı var; X11 arka ucu yalnızca fare gönderir.

## Font

Çalışma anında font dosyası gerekmez; atlas koda gömülü. `tools/bakefont.c` kendi TrueType okuyucusuyla (cmap 4, glyf basit + bileşik) çizgileri çıkarır ve SDF üretir. Başka bir fontla yeniden üretmek için:

```bash
make font FONT=/yol/font.ttf
```

Noto Sans: SIL Open Font License.
