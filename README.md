# KAAN Flight Console

C11 + OpenGL ES 2.0 + EGL ile yazılmış etkileşimli 3B uçuş konsolu demosu. GLFW/SDL yok; pencere ve çizim yüzeyi tek bir arayüzün (`include/platform.h`) arkasında.

![Overview](docs/overview-side.png)

## Derleme ve çalıştırma (Linux)

Gerekenler: `cmake`, bir C derleyicisi, `libegl-dev`, `libgles2-dev`, `libx11-dev`.

```bash
cmake -S . -B build && cmake --build build -j
./build/kaan-console          # 1600x900 pencere, F12 = ekran görüntüsü (shots/)
./build/kaan-shots shots      # pencere açmadan tüm ekranların görüntüsü (EGL pbuffer)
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
| `src/font_data.h` | Gömülü SDF font atlası (`tools/bakefont.c` ile NotoSans-Bold'dan üretildi) |

## Başka platforma taşımak

`app.c` ve diğer çekirdek dosyalar pencere sistemini bilmez; yalnızca GLES 2.0 çağırır. Yeni platform = `platform.h`'deki beş fonksiyonu uygulayan tek bir dosya (`platform_create`, `platform_poll_event`, `platform_swap`, `platform_time`, `platform_destroy`). Yerel pencereyi oluşturup `egl_context_create()`'e verin; girdileri `PlatformEvent`'e çevirin. Örnek: Wayland (`wl_egl_window`), DRM/KMS (`gbm_surface`), Android (`ANativeWindow`). Dokunmatik iki parmak yakınlaştırma için olay modelinde `pointer` alanı var; X11 arka ucu yalnızca fare gönderir.

## Font

Çalışma anında font bağımlılığı yok. Atlası yeniden üretmek için:

```bash
cc tools/bakefont.c $(pkg-config --cflags --libs freetype2) -o bakefont
./bakefont /usr/share/fonts/truetype/noto/NotoSans-Bold.ttf > src/font_data.h
```

Noto Sans: SIL Open Font License.
