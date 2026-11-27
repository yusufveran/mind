/*basit zeka test bölümü*/

#include <stdio.h>
#include <string.h> 
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <strings.h>      //strncasecmp: büyük/küçük harf farketmeden karşılaştırma ("Cookie:" = "cookie:")
#include <sys/time.h>     //struct timeval: recv için zaman aşımı
#include <sys/random.h>   //getrandom: işletim sisteminden tahmin edilemez rastgele baytlar
#include <crypt.h>        //crypt: şifre hash'i (derlerken -lcrypt gerekiyor)

#define GIRDI_BOYUT 100   //main'in klavyeden okuduğu satırın boyutu
#define CEVAP_BOYUT 300   //cevap dizisinin boyutu (dosyadan gelen cevap + önündeki yazı sığsın diye daha büyük)

/*durumlar: konuşmanın neresindeyiz, yani bir sonraki satırın ne anlama geleceği*/
#define BOSTA           0   //yeni bir komut ya da soru bekleniyor
#define AD_BEKLE        1   //admin girişi: kullanıcı adı bekleniyor
#define SIFRE_BEKLE     2   //admin girişi: şifre bekleniyor
#define UNUT_SORU       3   //unut: silinecek soru bekleniyor
#define GUNCELLE_SORU   4   //güncelle: cevabı değişecek soru bekleniyor
#define GUNCELLE_CEVAP  5   //güncelle: yeni cevap bekleniyor
#define EVET_HAYIR      6   //öğrenme: "biliyor musun?" sorusunun cevabı bekleniyor
#define OGRET_CEVAP     7   //öğrenme: öğretilecek cevap bekleniyor

/*10.7: çerez artık 0,1,2 gibi tahmin edilebilir bir sıra numarası değil, 32 haneli rastgele bir anahtar.*/
/*16 rastgele bayt, her bayt 2 onaltılık hane ("a3") olarak yazılıyor: 16*2 = 32 hane + '\0'*/
#define ANAHTAR_BOYUT 33

/*isle'nin çağrılar arasında unutmaması gereken her şey*/
struct oturum {
    int durum;                  //yukarıdaki durumlardan biri
    int onay;                   //admin girişi onayı
    char bekleyen[GIRDI_BOYUT]; //bir sonraki adıma kadar saklanan şey
    char anahtar[ANAHTAR_BOYUT];//bu oturumun çerezi; boşsa ("") bu yer kullanılmıyor
};
/*tarayıcının yolladığı satırlar bizim sorulardan uzun: kodlanmış Türkçe harf 6 karakter (ç → %C3%A7),*/
/*User-Agent gibi başlıklar 100 karakteri rahat geçiyor*/
#define ISTEK_BOYUT 1024
#define KODLU_SORU_BOYUT 300   //url_coz'dan önceki soru (çözülünce kısalıyor)
#define MAX_SATIR 100          //bir istekte en fazla bu kadar başlık satırı kabul ediyoruz
#define ZAMAN_ASIMI 3          //saniye: bu kadar süre hiçbir şey yollamayan bağlantıyı kapatıyoruz

#define MAX_OTURUM 100
struct oturum oturumlar[MAX_OTURUM];   //bütün tarayıcıların oturumları, bağlantı kapanınca silinmiyor
int sonraki_yer = 0;                   //yeni oturum dizinin neresine yazılacak (dolunca baştan)

/*isteğin hangi yöntemle geldiği (istek satırının ilk kelimesi)*/
#define YONTEM_YOK  0   //henüz okumadık ya da tanımadığımız bir şey geldi
#define YONTEM_GET  1   //sayfayı ilk açış: soru yok
#define YONTEM_POST 2   //form gönderildi: soru isteğin gövdesinde

struct satir_tampon {
    char veri[ISTEK_BOYUT];
    int dolu;
    int satir_no;
    int yontem;                    //YONTEM_ ile başlayanlardan biri
    int yol_dogru;                 //istenen adres "/" mi? (favicon.ico gibi şeylere 404 diyoruz)
    char cerez[ANAHTAR_BOYUT];     //tarayıcının yolladığı anahtar ("" = çerez yok)
    int govde_boyu;                //Content-Length: başlıklardan sonra kaç bayt gövde gelecek
    int govdede;                   //1 = başlıklar bitti, şimdi gövdeyi okuyoruz
    char govde[KODLU_SORU_BOYUT + 10];   //"soru=..." (+10: "soru=" ve '\0' için yer)
    int govde_dolu;
};

/*fonksiyonlar*/
    int isle(struct oturum *o, char girdi[], char cevap[]);
    void temizle(char s[]);
    void normallestir(char s[], int boyut);
    int bul(char soru[], char cevap[]);
    int giris_kontrol(char ad[], char sifre[]);
    void kaydet(char soru[], char cevap[]);
    int hesapla(char soru[], char cevap[]);
    void oneri(char soru[], char cevap[]);
    int unut(char soru[]);
    int guncelle(char soru[], char yeni_cevap[]);
    int parca_isle(struct satir_tampon *tampon, int baglanan, char parca[], int n);
    int cevapla(struct satir_tampon *tampon, int baglanan);
    void hata_yolla(int fd, char durum[], char mesaj[]);
    struct oturum *oturum_bul(char anahtar[], int *yeni);
    void url_coz(char s[]);
    void yolla(int fd, char s[]);
    void yolla_kacisli(int fd, char s[]);
    int sifre_uret(void);

/*bilgi kayıt dosyaları*/

    FILE *kayit_dosyasi;
    FILE *admin;
    FILE *bekleme;

/*frontend: satırı okur, isle'ye verir, cevabı ekrana yazar. hiçbir karar vermez*/
/*10.4'te fgets yerine "ağdan oku", printf yerine "ağa yaz" gelecek, isle değişmeyecek*/
int sayac = 0;

int main(int argc, char *argv[])
{
    /*"./test_updated sifre" diye çalıştırılırsa sunucu açılmaz: şifre sorup hash'ini ekrana yazar*/
    /*argc = kaç kelime yazıldı (programın adı dahil), argv = o kelimeler*/
    if (argc == 2 && strcmp(argv[1], "sifre") == 0)
    {
        return sifre_uret();
    }

    struct addrinfo ipucu, *liste, *p;
    /*adres bilgilerimiz bu struct'ta kayıtlı*/

    memset(&ipucu, 0,sizeof(ipucu));
    /*stuct içini temizliyoruz*/

    ipucu.ai_family = AF_UNSPEC;
    /*IPV4 ve IPV6 farketmez*/

    ipucu.ai_socktype = SOCK_STREAM;
    /*TCP protokolü*/

    ipucu.ai_flags = AI_PASSIVE;
    /*sokete dinleme rolünü(server) veriyoruz*/

    int r = getaddrinfo(NULL,"3490",&ipucu,&liste);
    /*3490 portuna localhost olarak bağlıyoruz*/
    /*aynı zamanda addrinfo ya adres bilgisini veriyoruz*/

    if (r != 0)
    {
        fprintf(stderr,"getaddrinfo: %s\n", gai_strerror(r));
        /*hata mesajı*/
        return 1;
    }

    int fd;

    for (p = liste;p != NULL; p = p->ai_next)
    {
        fd = socket(p->ai_family,p->ai_socktype,p->ai_protocol);
        /*socketi(uç) yerleştiriyoruz*/
        
        if (fd == -1)
        {
            perror("socket");
            continue;
        }
        
        int evet = 1;
        
        setsockopt(fd, SOL_SOCKET,SO_REUSEADDR, &evet,sizeof(evet));
        /*soketin ayarlarını düzeltiyoruz*/

        if (bind(fd,p->ai_addr,p->ai_addrlen) == -1)
        {
            /*soketi porta bağlıyoruz şuan temelde sunucumuz oluştu*/

            perror("bind");
            close(fd);
            continue;
        }
        

        printf("soket acildi, fd=%d\n",fd);
        break;
    }

    freeaddrinfo(liste);

    if (p == NULL)
    {
    fprintf(stderr,"hicbirine baglanamadım\n");
    /*hata mesajı*/
    return 1;
    }

    if (listen(fd,10) == -1)
    {
        perror("listen");
        close(fd);
        return 1;
    }
   
    while (1)
    {
    
    printf("dinliyorum (fd=%d)\n",fd);
    int baglanan = accept(fd,NULL,NULL);
    if (baglanan == -1)
    {
        perror("accept");
        close(fd);
        return 1;
    }

    printf("biri baglandi (fd=%d)\n",baglanan);
    sayac++;
    printf("%d. bağlantı : ",sayac);
    char tampon[256];

    /*10.7: sunucumuz aynı anda tek bağlantıyla ilgileniyor. Bağlanıp hiçbir şey yollamayan biri*/
    /*(ya da tarayıcının "belki lazım olur" diye önceden açtığı boş bağlantı) recv'de herkesi sonsuza kadar*/
    /*bekletirdi. Bu ayarla recv en fazla ZAMAN_ASIMI saniye bekleyip -1 döndürüyor, biz de bağlantıyı kapatıyoruz*/
    struct timeval sure = {ZAMAN_ASIMI, 0};   //{saniye, mikrosaniye}
    setsockopt(baglanan, SOL_SOCKET, SO_RCVTIMEO, &sure, sizeof(sure));

    struct satir_tampon st;
    memset(&st, 0, sizeof(st));   //bütün sayılar 0, bütün diziler "" (yontem = YONTEM_YOK, cerez = "")
    st.satir_no = 1;

    while (1)
    {
        int n = recv(baglanan,tampon,sizeof(tampon)-1,0);
        if (n == -1)
        {
            perror("recv");
            break;
        }
        if (n == 0)
        {
            printf("karşı taraf bağlantıyı kesti\n");
            break;
        }
    if (parca_isle(&st, baglanan, tampon, n) == 0)
    {
    break;
    }    
    }
    close(baglanan);
    }

    close(fd);

    return 0;
    
}

/*backend: bir satır alır, ekranda görünecek cevabı cevap dizisine yazar*/
/*ekrana yazmaz, klavyeden okumaz. program bitmeliyse 0, devam etmeliyse 1 döndürür*/
int isle(struct oturum *o, char girdi[], char cevap[]){

    temizle(girdi);
    cevap[0] = '\0';   //hiçbir şey yazmazsak cevap boş kalsın

    /*önce: bir şey bekliyor muyuz?*/

    if (o->durum == AD_BEKLE)   //girdi = kullanıcı adı
    {
        strcpy(o->bekleyen,girdi);   //girdi bir sonraki turda silineceği için şifre gelene kadar saklıyoruz
        strcpy(cevap,"şifreniz:");
        o->durum = SIFRE_BEKLE;
    }
    else if (o->durum == SIFRE_BEKLE)   //girdi = şifre, ad bekleyen'de
    {
        o->onay = 0;   //yeni giriş denemesi, önceki girişi sayma

        int sonuc = giris_kontrol(o->bekleyen,girdi);
        if (sonuc == 1)
        {
            o->onay = 1;
            strcpy(cevap,"admin olarak giriş yapıldı");
        }
        else if (sonuc == -1)
        {
            strcpy(cevap,"yetkililer dosyası bulunamadı");
        }
        else
        {
            strcpy(cevap,"giriş başarısız");
        }
        o->durum = BOSTA;
    }
    else if (o->durum == UNUT_SORU)   //girdi = silinecek soru
    {
        normallestir(girdi,GIRDI_BOYUT);   //kayıttakine uygun girdi

        if (strcmp(girdi,"\n") == 0)
        {
            strcpy(cevap,"soru boş olamaz");
        }
        else if (unut(girdi) == 1)
        {
            strcpy(cevap,"soru unutuldu");
        }
        else
        {
            strcpy(cevap,"bu soru kayıtlı değil");
        }
        o->durum = BOSTA;
    }
    else if (o->durum == GUNCELLE_SORU)   //girdi = cevabı değişecek soru
    {
        normallestir(girdi,GIRDI_BOYUT);   //kayıtlar normalleştirilmiş halde duruyor
        char eski_cevap[GIRDI_BOYUT];

        if (strcmp(girdi,"\n") == 0)
        {
            strcpy(cevap,"soru boş olamaz");
            o->durum = BOSTA;
        }
        else if (bul(girdi,eski_cevap) == 0)   //kayıtlı değilse yeni cevabı boşuna sormuyoruz
        {
            strcpy(cevap,"bu soru kayıtlı değil, güncellenemedi");
            o->durum = BOSTA;
        }
        else
        {
            strcpy(o->bekleyen,girdi);   //yeni cevap gelene kadar soruyu saklıyoruz
            snprintf(cevap,CEVAP_BOYUT,"şu anki cevabı: %s\nyeni cevap nedir?",eski_cevap);
            o->durum = GUNCELLE_CEVAP;
        }
    }
    else if (o->durum == GUNCELLE_CEVAP)   //girdi = yeni cevap, soru bekleyen'de
    {
        if (strcmp(girdi,"\n") == 0)
        {
            strcpy(cevap,"cevap boş olamaz");
        }
        else if (guncelle(o->bekleyen,girdi) == 1)
        {
            strcpy(cevap,"cevap güncellendi");
        }
        else
        {
            strcpy(cevap,"bu soru kayıtlı değil, güncellenemedi");
        }
        o->durum = BOSTA;
    }
    else if (o->durum == EVET_HAYIR)   //girdi = "biliyor musun?" sorusunun cevabı
    {
        if (strcmp(girdi,"evet\n") == 0)
        {
            strcpy(cevap,"cevap nedir?");
            o->durum = OGRET_CEVAP;
        }
        else if (strcmp(girdi,"hayır\n") == 0)
        {
            strcpy(cevap,"tamam");
            o->durum = BOSTA;
        }
        else
        {
            /*durumu değiştirmiyoruz: bir sonraki satır yine evet/hayır sayılacak*/
            /*ogren'deki while(1) döngüsünün yaptığı işi artık bu yapıyor*/
            strcpy(cevap,"yanlış girdi tekrar deneyiniz (evet veya hayır):");
        }
    }
    else if (o->durum == OGRET_CEVAP)   //girdi = öğretilen cevap, soru bekleyen'de
    {
        if (strcmp(girdi,"\n") == 0)   //boş cevap kaydetmiyoruz, cevap beklemeye devam
        {
            strcpy(cevap,"cevap boş olamaz, tekrar yazınız:");
        }
        else
        {
            kaydet(o->bekleyen,girdi);
            strcpy(cevap,"öğrendim, teşekkürler");
            o->durum = BOSTA;
        }
    }

    /*hiçbir şey beklemiyoruz (BOSTA): yeni bir komut ya da soru geldi*/

    else
    {
        normallestir(girdi,GIRDI_BOYUT);

        if (strcmp(girdi,"\n") == 0)   //boş girdi, cevap boş kalıyor
        {
            return 1;
        }

        if (strcmp(girdi,"çık\n") == 0)   //kullanıcının çıkış kapısı
        {
            return 0;   //break'i main yapacak
        }

        if (strcmp(girdi,"admin\n") == 0 || strcmp(girdi,"admın\n") == 0)   //admin giriş portalı
        {
            strcpy(cevap,"kullanıcı adınız:");
            o->durum = AD_BEKLE;
        }
        else if (strcmp(girdi,"unut\n") == 0)   //admin only
        {
            if (o->onay != 1)
            {
                strcpy(cevap,"bu komut için admin girişi gerekli");
            }
            else
            {
                strcpy(cevap,"hangi soruyu unutayım?:");
                o->durum = UNUT_SORU;
            }
        }
        else if (strcmp(girdi,"güncelle\n") == 0)   //admin only
        {
            if (o->onay != 1)
            {
                strcpy(cevap,"bu komut için admin girişi gerekli");
            }
            else
            {
                strcpy(cevap,"hangi sorunun cevabını güncelleyelim?:");
                o->durum = GUNCELLE_SORU;
            }
        }
        else if (hesapla(girdi,cevap) == 1)   //matematik sorusu: cevap hemen hazır, durum değişmez
        {
        }
        else
        {
            char bulunan[GIRDI_BOYUT];

            if (bul(girdi,bulunan) == 1)   //kayıtlı soru: cevap hemen hazır, durum değişmez
            {
                snprintf(cevap,CEVAP_BOYUT,"%s",bulunan);
            }
            else if (o->onay == 1)   //admin only: öğrenmeye başla
            {
                strcpy(o->bekleyen,girdi);   //cevap iki satır sonra gelecek, soruyu o zamana kadar saklıyoruz
                strcpy(cevap,"bu sorunun cevabını bilmiyorum ama sen söylersen öğrenebilirim;\n"
                             "bu sorunun cevabını biliyor musun? (evet veya hayır):");
                o->durum = EVET_HAYIR;
            }
            else   //users
            {
                oneri(girdi,cevap);
            }
        }
    }

    return 1;
}

/*fazla boşlukları kaldırma*/
void temizle(char s[]){

    int ilk_uzunluk = strlen(s);
    int uzunluk = ilk_uzunluk;

    
    if (uzunluk > 0 && s[uzunluk-1] == '\n')
    {
        uzunluk--;
    }

    
    while (uzunluk > 0 && s[uzunluk-1] == ' ')
    {
        uzunluk--;
    }

    
    if (uzunluk < ilk_uzunluk)
    {
        s[uzunluk] = '\n';
        s[uzunluk+1] = '\0';
    }

}

/*büyük harf kelimeler arası fazla boşluk ve türkçe karakter içeren soruları tek tip soruya döüştürür*/
/*made by claude code */

void normallestir(char s[], int boyut){  

    char yeni[200];
    int y = 0;   //yeni dizide sıradaki boş yer

    for (int i = 0; s[i] != '\0' && s[i] != '\n'; i++)
    {
        unsigned char c = s[i];
        unsigned char sonraki = s[i+1];
        char harf[2];   //bu turda yeni diziye eklenecek byte'lar
        int n = 1;      //kaç byte eklenecek

        if (c == ' ' || c == '\t')
        {
            if (y == 0 || yeni[y-1] == ' ')   //baştaki boşluk ya da üst üste ikinci boşluk: atla
            {
                continue;
            }
            harf[0] = ' ';
        }
        else if (c == 'I')   //Türkçede I'nın küçüğü ı (0xC4 0xB1)
        {
            harf[0] = (char)0xC4; harf[1] = (char)0xB1; n = 2;
        }
        else if (c >= 'A' && c <= 'Z')   //diğer İngilizce büyük harfler
        {
            harf[0] = c + ('a' - 'A');
        }
        else if (c == 0xC4 && sonraki == 0xB0)   //İ -> i
        {
            harf[0] = 'i';
            i++;   //ikinci byte'ı da okuduk
        }
        else if (c == 0xC3 && (sonraki == 0x87 || sonraki == 0x96 || sonraki == 0x9C))   //Ç Ö Ü -> ç ö ü
        {
            harf[0] = c; harf[1] = sonraki + 0x20; n = 2;
            i++;
        }
        else if ((c == 0xC4 || c == 0xC5) && sonraki == 0x9E)   //Ğ Ş -> ğ ş
        {
            harf[0] = c; harf[1] = 0x9F; n = 2;
            i++;
        }
        else if (c >= 0xC0 && (sonraki & 0xC0) == 0x80)   //diğer 2 byte'lık harfler (ç, ş, é...) olduğu gibi
        {
            harf[0] = c; harf[1] = sonraki; n = 2;
            i++;
        }
        else
        {
            harf[0] = c;
        }

        if (y + n > boyut - 2)   //\n ve \0 için yer kalmadı; harfi yarım bırakmamak için burada duruyoruz
        {
            break;
        }
        for (int k = 0; k < n; k++)
        {
            yeni[y] = harf[k];
            y++;
        }
    }

    /*sondaki boşlukları ve ? ! . işaretlerini atıyoruz ("ankara kaç harfli ?!" gibi)*/
    while (y > 0 && (yeni[y-1] == ' ' || yeni[y-1] == '?' || yeni[y-1] == '!' || yeni[y-1] == '.'))
    {
        y--;
    }

    yeni[y] = '\n';
    yeni[y+1] = '\0';
    strcpy(s,yeni);   //y en fazla boyut-2 olduğu için s'ye sığıyor
}

/*soru kayıt dosyasında varsa cevabını (sonundaki \n olmadan) cevap'a yazıp 1 döndürür, yoksa 0 döndürür*/
/*eskiden main'in içindeki arama döngüsüydü; unut'taki gibi her turda iki satır okuyoruz: soru ve altındaki cevap*/
int bul(char soru[], char cevap[])
{
    FILE *dosya = fopen("kayıt dosyası","r");
    if (dosya == NULL)   //bu daha önce hiç kaydın yapılmadığı anlamına geliyor
    {
        return 0;
    }

    char satır[100];
    char alt[100];
    int bulundu = 0;

    while (fgets(satır,sizeof(satır),dosya) != NULL)   //bu satır soru
    {
        if (fgets(alt,sizeof(alt),dosya) == NULL) {break;}   //altındaki satır cevap; cevabı olmayan son satırda dur

        if (strcmp(satır,soru) == 0)
        {
            strcpy(cevap,alt);
            int n = strlen(cevap);
            if (n > 0 && cevap[n-1] == '\n') {cevap[n-1] = '\0';}   //\n'yi main ekrana yazarken kendisi koyuyor
            bulundu = 1;
            break;
        }
    }

    fclose(dosya);
    return bulundu;
}

/*ad ve şifre yetkililer dosyasında eşleşiyorsa 1, eşleşmiyorsa 0, dosya yoksa -1 döndürür*/
/*eskiden main'deki admin bloğunun içindeydi*/
int giris_kontrol(char ad[], char sifre[])
{
    admin = fopen("yetkililer","r");
    if (admin == NULL)
    {
        return -1;
    }

    char okuyucu[100];
    char kayitli_sifre[100];
    int sonuc = 0;

    /*10.7: dosyada artık şifrenin kendisi değil hash'i duruyor ("$y$j9T$..." gibi). Hash tek yönlü bir*/
    /*karıştırma: şifreden hash hesaplanır ama hash'ten şifre geri bulunamaz. Kontrol için girilen şifrenin*/
    /*hash'ini hesaplayıp kayıtlı hash ile karşılaştırıyoruz. crypt'e ikinci parametre olarak kayıtlı hash'i*/
    /*veriyoruz çünkü içinde "hangi yöntem ve hangi tuz (salt)" bilgisi var; crypt aynısını kullanıyor*/
    char sade_sifre[100];
    snprintf(sade_sifre, sizeof(sade_sifre), "%s", sifre);
    sade_sifre[strcspn(sade_sifre, "\n")] = '\0';   //strcspn: ilk \n'nin yeri (yoksa sonun yeri); oraya \0 koyuyoruz

    while (fgets(okuyucu,sizeof(okuyucu),admin) != NULL)   //kullanıcı ad
    {
        if (fgets(kayitli_sifre,sizeof(kayitli_sifre),admin) == NULL) {break;}   //sifre hash'i

        if (strcmp(ad,okuyucu) == 0)
        {
            kayitli_sifre[strcspn(kayitli_sifre, "\n")] = '\0';

            if (kayitli_sifre[0] != '$')   //hash'ler hep $ ile başlar; bu eski, açık yazılmış bir şifre
            {
                printf("UYARI: yetkililer dosyasında şifre hash'lenmemiş. './test_updated sifre' ile hash üretin\n");
            }
            else
            {
                char *hesaplanan = crypt(sade_sifre, kayitli_sifre);
                if (hesaplanan != NULL && strcmp(hesaplanan, kayitli_sifre) == 0)
                {
                    sonuc = 1;
                }
            }
            break;
        }
    }
    fclose(admin);

    return sonuc;
}

/*soru ve cevabı kayıt dosyasının sonuna ekler (eskiden ogren'in "evet" kolundaydı)*/
void kaydet(char soru[], char cevap[])
{
    /*dosyada her soru ve cevap ayrı satırda olmalı, \n yoksa ekliyoruz (yoksa sonraki kayıtla aynı satıra yapışır)*/
    kayit_dosyasi = fopen("kayıt dosyası","a");
    if (kayit_dosyasi == NULL)
    {
        return;
    }
    fputs(soru,kayit_dosyasi);
    if (soru[strlen(soru)-1] != '\n') {fputs("\n",kayit_dosyasi);}
    fputs(cevap,kayit_dosyasi);
    if (cevap[strlen(cevap)-1] != '\n') {fputs("\n",kayit_dosyasi);}
    fclose(kayit_dosyasi);
}

/*matematik sorusuysa sonucu cevap'a yazıp 1 döndürür, değilse 0 döndürür*/
/*snprintf printf gibi çalışır ama ekrana değil cevap dizisine yazar; CEVAP_BOYUT da fgets'teki sizeof gibi sınır*/
int hesapla(char soru[], char cevap[]){

    int s1,s2;
    char i;
    int son;   //sscanf'in soruda nereye kadar okuduğu

    /*sscanf kaç parça okuyabildiğini döndürür: "42+9" için 3, "ankara kaç harfli" için 0*/
    /*" %c" deki boşluk "42 + 9" gibi boşluklu yazımda işaretten önceki boşluğu atlar*/
    /*%n ise sona kadar okuyup okumadığımızı anlamak için: "3-5 yaş arası..." matematik sorusu değil*/
    int okunan = sscanf(soru,"%d %c%d %n",&s1,&i,&s2,&son);

    if (okunan != 3 || soru[son] != '\0')
    {
        return 0;
    }

    if (i == '+')
    {
        snprintf(cevap,CEVAP_BOYUT,"%d",s1+s2);
    }
    else if (i == '-')
    {
        snprintf(cevap,CEVAP_BOYUT,"%d",s1-s2);
    }
    else if (i == '*')
    {
        snprintf(cevap,CEVAP_BOYUT,"%d",s1*s2);
    }
    else if (i == '/')
    {
        if (s2 == 0)
        {
            strcpy(cevap,"sıfıra bölme tanımsızdır");
        }
        else
        {
            snprintf(cevap,CEVAP_BOYUT,"%d",s1/s2);
        }
    }
    else
    {
        return 0;   //tanımadığımız bir işaret ("5x3" gibi), normal soru gibi davran
    }

    return 1;
}

void oneri(char soru[], char cevap[])
{
    /*aynı soru daha önce önerildiyse listeye tekrar eklemiyoruz*/
    bekleme = fopen("öneriler","r");
    if (bekleme != NULL)
    {
        char satır[100];
        while (fgets(satır,sizeof(satır),bekleme) != NULL)
        {
            if (strcmp(satır,soru) == 0)
            {
                fclose(bekleme);
                strcpy(cevap,"sorunuzun cevabı sistemde yok, bu soru zaten beklenenler listesinde");
                return;
            }
        }
        fclose(bekleme);
    }

    strcpy(cevap,"sorunuzun cevabı sistemde yok ama sorunuz beklenenler listesine alındı");
    bekleme = fopen("öneriler","a");
    if (bekleme == NULL)
    {
        return;
    }
    fputs(soru,bekleme);
    if (soru[strlen(soru)-1] != '\n') {fputs("\n",bekleme);}
    fclose(bekleme);
}

/*soru kayıtlıysa soruyu ve cevabını silip 1 döndürür, kayıtlı değilse 0 döndürür*/
/*dosyanın ortasından satır silinemediği için silinecek çift hariç her şeyi geçici bir dosyaya kopyalıyoruz,*/
/*sonra geçici dosyayı asıl dosyanın yerine koyuyoruz*/
int unut(char soru[])
{
    FILE *eski = fopen("kayıt dosyası","r");
    if (eski == NULL)   //hiç kayıt yoksa silinecek bir şey de yok
    {
        return 0;
    }

    FILE *yeni = fopen("kayıt dosyası.tmp","w");
    if (yeni == NULL)
    {
        fclose(eski);
        return 0;
    }

    char okuma[100];
    char cevap[100];
    int bulundu = 0;

    while (fgets(okuma,sizeof(okuma),eski) != NULL)   //bu satır soru
    {
        if (fgets(cevap,sizeof(cevap),eski) == NULL)   //cevabı olmayan son satır: olduğu gibi bırakıp duruyoruz
        {
            fputs(okuma,yeni);
            break;
        }

        if (bulundu == 0 && strcmp(okuma,soru) == 0)
        {
            bulundu = 1;   //bu çifti yeni dosyaya hiç yazmıyoruz, silinmiş oluyor
        }
        else
        {
            fputs(okuma,yeni);   //diğer kayıtlar aynen kopyalanıyor
            fputs(cevap,yeni);
        }
    }

    fclose(eski);
    fclose(yeni);

    if (bulundu == 1)
    {
        rename("kayıt dosyası.tmp","kayıt dosyası");   //guncelle'deki gibi: remove yerine doğrudan rename
    }
    else
    {
        remove("kayıt dosyası.tmp");   //değişiklik yok, geçici dosyayı siliyoruz
    }

    return bulundu;
}

/*soru kayıtlıysa cevabını yeni_cevap ile değiştirip 1 döndürür, kayıtlı değilse 0 döndürür*/
/*dosyanın ortasındaki bir satır doğrudan değiştirilemediği için her şeyi geçici bir dosyaya kopyalıyoruz,*/
/*eşleşen sorunun altına eski cevap yerine yenisini yazıyoruz, sonra geçici dosyayı asıl dosyanın yerine koyuyoruz*/
int guncelle(char soru[], char yeni_cevap[])
{
    FILE *eski = fopen("kayıt dosyası","r");
    if (eski == NULL)   //hiç kayıt yoksa güncellenecek bir şey de yok
    {
        return 0;
    }

    FILE *yeni = fopen("kayıt dosyası.tmp","w");
    if (yeni == NULL)
    {
        fclose(eski);
        return 0;
    }

    char satır[100];
    char cevap[100];
    int bulundu = 0;

    while (fgets(satır,sizeof(satır),eski) != NULL)   //bu satır soru
    {
        fputs(satır,yeni);   //soru her durumda aynen kalıyor

        if (fgets(cevap,sizeof(cevap),eski) == NULL) {break;}   //altındaki satır cevap; cevabı olmayan son satırda dur

        if (bulundu == 0 && strcmp(satır,soru) == 0)
        {
            fputs(yeni_cevap,yeni);   //eski cevabı atlayıp yenisini yazıyoruz
            if (yeni_cevap[strlen(yeni_cevap)-1] != '\n') {fputs("\n",yeni);}
            bulundu = 1;
        }
        else
        {
            fputs(cevap,yeni);   //diğer kayıtların cevabı aynen kopyalanıyor
        }
    }

    fclose(eski);
    fclose(yeni);

    if (bulundu == 1)
    {
        /*rename var olan dosyanın üzerine yazar; önce remove yapsaydık, ikisinin arasında program*/
        /*kapanırsa elimizde hiç kayıt dosyası kalmazdı. rename ile ya eski ya yeni dosya her zaman duruyor*/
        rename("kayıt dosyası.tmp","kayıt dosyası");
    }
    else
    {
        remove("kayıt dosyası.tmp");   //değişiklik yok, geçici dosyayı siliyoruz
    }

    return bulundu;
}
/*isteği harf harf okur. Satır bitince ne olduğuna bakar (istek satırı, Cookie, Content-Length, boş satır).*/
/*Başlıklar bitince, POST ise gövdeyi de okur. İstek tamamen gelince cevapla'yı çağırır.*/
/*bağlantı kapanmalıysa 0, daha veri bekliyorsak 1 döndürür*/
int parca_isle(struct satir_tampon *tampon, int baglanan, char parca[], int n)
{
    for (int d = 0; d < n; d++)
    {
        /*10.7: POST'ta başlıklardan sonra bir gövde gelir ("soru=ankara+ka%C3%A7"). Gövde satır değildir,*/
        /*sonunda \n yoktur; kaç bayt olduğunu Content-Length başlığı söyler. O kadar bayt sayıp duruyoruz*/
        if (tampon->govdede == 1)
        {
            tampon->govde[tampon->govde_dolu] = parca[d];   //govde_boyu'nu baştan sınırladık, taşmaz
            tampon->govde_dolu++;
            if (tampon->govde_dolu == tampon->govde_boyu)
            {
                tampon->govde[tampon->govde_dolu] = '\0';
                return cevapla(tampon, baglanan);
            }
            continue;
        }

        if (parca[d] == '\r') continue;

        if (parca[d] != '\n')
        {
            if (tampon->dolu < ISTEK_BOYUT - 1)   //'\0'a yer kalsın; sığmayan kısım atılıyor
            {
                tampon->veri[tampon->dolu] = parca[d];
                tampon->dolu++;
            }
            continue;
        }

        /*buraya geldiysek bir satır bitti*/
        tampon->veri[tampon->dolu] = '\0';

        if (tampon->satir_no == 1)   //istek satırı: "GET / HTTP/1.1" ya da "POST / HTTP/1.1"
        {
            char yontem[8];
            char yol[64];
            /*%7s: en fazla 7 harf (yontem[8]'e sığsın), %63s aynı şekilde. İki parça okunamazsa bozuk istek*/
            if (sscanf(tampon->veri, "%7s %63s", yontem, yol) == 2)
            {
                if (strcmp(yontem, "GET") == 0)  tampon->yontem = YONTEM_GET;
                if (strcmp(yontem, "POST") == 0) tampon->yontem = YONTEM_POST;
                if (strcmp(yol, "/") == 0)       tampon->yol_dogru = 1;
            }
        }
        else if (strncasecmp(tampon->veri, "Cookie:", 7) == 0)
        {
            char *yer = strstr(tampon->veri, "oturum=");
            if (yer != NULL)
            {
                /*%32[0-9a-f]: sadece 0-9 ve a-f harflerinden en fazla 32 tane. Başka bir şey gelirse orada durur*/
                sscanf(yer, "oturum=%32[0-9a-f]", tampon->cerez);
            }
        }
        else if (strncasecmp(tampon->veri, "Content-Length:", 15) == 0)
        {
            sscanf(tampon->veri + 15, "%d", &tampon->govde_boyu);   //+15: "Content-Length:" kısmını atla
        }
        else if (tampon->dolu == 0)   //boş satır: başlıklar bitti
        {
            if (tampon->yontem == YONTEM_POST && tampon->govde_boyu > 0)
            {
                /*gövde govde dizisine sığmayacak kadar büyükse (ya da sayı saçmaysa) hiç okumuyoruz*/
                if (tampon->govde_boyu > (int)sizeof(tampon->govde) - 1)
                {
                    hata_yolla(baglanan, "413 Payload Too Large", "soru çok uzun");
                    return 0;
                }
                tampon->govdede = 1;   //sonraki baytlar gövde
                continue;
            }
            return cevapla(tampon, baglanan);   //gövde yok: istek tamam
        }
        //diğer satırlar (Host:, User-Agent: ...) hiçbir şey yapmadan geçiyor

        tampon->dolu = 0;
        tampon->satir_no++;

        if (tampon->satir_no > MAX_SATIR)   //bitmeyen başlık yağmuru: kesiyoruz
        {
            hata_yolla(baglanan, "400 Bad Request", "istek çok uzun");
            return 0;
        }
    }
    return 1;
}

/*istek tamamen geldi: oturumu bul, soruyu isle'ye ver, sayfayı yolla. Her zaman 0 döndürür (bağlantıyı kapat)*/
int cevapla(struct satir_tampon *tampon, int baglanan)
{
    /*10.7: tanımadığımız istekleri isle'ye hiç sokmuyoruz*/
    if (tampon->yontem == YONTEM_YOK)
    {
        hata_yolla(baglanan, "400 Bad Request", "istek anlaşılamadı");
        return 0;
    }
    if (tampon->yol_dogru == 0)   //favicon.ico, /admin, /../../etc/passwd ... hepsine aynı cevap
    {
        hata_yolla(baglanan, "404 Not Found", "böyle bir sayfa yok");
        return 0;
    }

    int yeni;
    struct oturum *o = oturum_bul(tampon->cerez, &yeni);

    char girdi[GIRDI_BOYUT];
    char cevap[CEVAP_BOYUT];
    cevap[0] = '\0';   //soru yoksa cevap boş kalsın

    /*soru sadece POST'un gövdesinde gelir. GET = sayfayı ilk açış, soru yok*/
    if (tampon->yontem == YONTEM_POST && strncmp(tampon->govde, "soru=", 5) == 0)
    {
        char *soru = tampon->govde + 5;   //"soru=" kısmından sonrası
        soru[strcspn(soru, "&")] = '\0';  //formda başka alan olursa "&" ile ayrılır; ilk alandan sonrasını at
        url_coz(soru);

        /*şifre yazılıyorsa sunucu ekranına bile yazmıyoruz: ekranı gören şifreyi görmesin*/
        if (o->durum == SIFRE_BEKLE)
        {
            printf("[şifre gizlendi]\n");
        }
        else
        {
            printf("[%s]\n", soru);
        }

        snprintf(girdi, sizeof(girdi), "%.98s", soru);   //en fazla 98 harf
        strcat(girdi, "\n");
        isle(o, girdi, cevap);
    }
    else
    {
        printf("[sayfa açıldı]\n");
    }

    yolla(baglanan, "HTTP/1.1 200 OK\r\n"
                    "Content-Type: text/html; charset=utf-8\r\n"
                    "Cache-Control: no-store\r\n"   //tarayıcı sayfayı (içindeki cevapları) diske saklamasın
                    "Connection: close\r\n");

    if (yeni == 1)   //yeni oturumsa anahtarını tarayıcıya söyle (boş satırdan ÖNCE)
    {
        char cerez[150];
        /*HttpOnly: sayfadaki JavaScript bu çereze dokunamaz (biri sayfaya kod sokmayı başarsa bile çalamaz)*/
        /*SameSite=Strict: başka bir site, kullanıcının tarayıcısına bizim siteye istek attırırsa çerez gitmez*/
        snprintf(cerez, sizeof(cerez), "Set-Cookie: oturum=%s; Path=/; HttpOnly; SameSite=Strict\r\n", o->anahtar);
        yolla(baglanan, cerez);
    }

    yolla(baglanan, "\r\n");   //başlıklar bitti

    /*sayfanın görünüşü: <style> içindeki CSS kuralları "hangi etiket nasıl görünsün" der.
      C açısından hiçbir şey değişmedi: hepsi yine yolla() ile giden sabit metinler.*/
    yolla(baglanan, "<!DOCTYPE html><html lang=\"tr\"><head><meta charset=\"utf-8\">"
                    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"   //telefonda düzgün görünsün
                    "<title>mind</title>"
                    "<style>"
                    "*{box-sizing:border-box}"
                    "body{margin:0;min-height:100vh;display:flex;align-items:flex-start;justify-content:center;"
                        "padding:12vh 16px 32px;font-family:system-ui,-apple-system,'Segoe UI',sans-serif;"
                        "background:linear-gradient(160deg,#eef2ff 0%,#fdf4ff 100%);color:#1e1b4b}"
                    ".kart{width:100%;max-width:560px;background:#fff;border-radius:20px;padding:32px;"
                        "box-shadow:0 10px 40px rgba(76,29,149,.12)}"
                    "h1{margin:0;font-size:2.4rem;letter-spacing:-.03em;"
                        "background:linear-gradient(90deg,#4f46e5,#c026d3);-webkit-background-clip:text;"
                        "background-clip:text;color:transparent}"
                    ".alt{margin:4px 0 24px;color:#6b7280}"
                    "form{display:flex;gap:8px}"
                    "input{flex:1;min-width:0;padding:12px 16px;font-size:1rem;border:2px solid #e0e7ff;"
                        "border-radius:12px;outline:none;transition:border-color .15s}"
                    "input:focus{border-color:#6366f1}"
                    "button{padding:12px 20px;font-size:1rem;font-weight:600;color:#fff;border:0;"
                        "border-radius:12px;background:#4f46e5;cursor:pointer}"
                    "button:hover{background:#4338ca}"
                    ".cevap{margin-top:24px;padding:16px 18px;background:#f5f3ff;border-left:4px solid #8b5cf6;"
                        "border-radius:10px;white-space:pre-line;line-height:1.5}"
                    ".etiket{display:block;font-size:.75rem;font-weight:700;text-transform:uppercase;"
                        "letter-spacing:.08em;color:#7c3aed;margin-bottom:6px}"
                    "</style></head><body><div class=\"kart\">"
                    "<h1>mind</h1>"
                    "<p class=\"alt\">bugün ne öğrenmek istersiniz?</p>"
                    /*10.7: method="post": soru adres çubuğunda (?soru=...) değil, isteğin gövdesinde gidiyor.*/
                    /*böylece şifre tarayıcı geçmişine ve sunucu kayıtlarına adres olarak düşmüyor*/
                    "<form action=\"/\" method=\"post\">");

    /*isle şifre bekliyorsa kutu type="password": yazılanlar ••• olarak görünür*/
    if (o->durum == SIFRE_BEKLE)
    {
        yolla(baglanan, "<input type=\"password\" name=\"soru\" placeholder=\"şifre\" autocomplete=\"current-password\" autofocus>");
    }
    else
    {
        yolla(baglanan, "<input name=\"soru\" placeholder=\"bir soru yazın...\" autocomplete=\"off\" autofocus>");
    }

    yolla(baglanan, "<button>sor</button></form>");

    if (cevap[0] != '\0')   //cevap varsa kutuyu göster, yoksa boş kutu çizme
    {
        yolla(baglanan, "<div class=\"cevap\"><span class=\"etiket\">mind</span>");
        yolla_kacisli(baglanan, cevap);   //10.7: cevaptaki < > & " sayfanın bir parçası sanılmasın
        yolla(baglanan, "</div>");
    }
    yolla(baglanan, "</div></body></html>");

    return 0;   //bağlantıyı kapat: tarayıcı "sayfa bitti" anlar
}

/*anahtarı verilen oturumu bulur. Bulamazsa (çerez yok, yanlış ya da sunucu yeniden başladı) yeni oturum açar*/
/*ve *yeni'yi 1 yapar (cevapla Set-Cookie yollasın diye). Her zaman bir oturum döndürür*/
struct oturum *oturum_bul(char anahtar[], int *yeni)
{
    *yeni = 0;

    if (anahtar[0] != '\0')   //boş çerez hiçbir oturumla eşleşmesin (boş yerlerin anahtarı da "")
    {
        for (int i = 0; i < MAX_OTURUM; i++)
        {
            if (strcmp(oturumlar[i].anahtar, anahtar) == 0)
            {
                return &oturumlar[i];
            }
        }
    }

    /*yeni oturum: dizi dolduysa en eski oturumun yerine yazıyoruz (o kişi yeni bir oturumla devam eder)*/
    struct oturum *o = &oturumlar[sonraki_yer];
    sonraki_yer = (sonraki_yer + 1) % MAX_OTURUM;   //% MAX_OTURUM: 99'dan sonra 0'a dön
    memset(o, 0, sizeof(struct oturum));            //durum = BOSTA, onay = 0

    /*getrandom: işletim sisteminden 16 tahmin edilemez bayt. rand() kullanmıyoruz çünkü rand'ın sırası*/
    /*birkaç sayı görülünce tahmin edilebilir; çerez tahmin edilirse biri admin oturumunu ele geçirir*/
    unsigned char bayt[16];
    if (getrandom(bayt, sizeof(bayt), 0) != (ssize_t)sizeof(bayt))
    {
        perror("getrandom");   //neredeyse imkânsız; olursa anahtar boş kalır ve oturum hiç bulunamaz
        *yeni = 1;
        return o;
    }
    for (int i = 0; i < 16; i++)
    {
        snprintf(&o->anahtar[i*2], 3, "%02x", bayt[i]);   //her bayt 2 hane: 171 → "ab"
    }

    *yeni = 1;
    return o;
}

/*hata durumunda kısa bir sayfa yollar. durum = "404 Not Found" gibi*/
void hata_yolla(int fd, char durum[], char mesaj[])
{
    char metin[300];
    snprintf(metin, sizeof(metin),
             "HTTP/1.1 %s\r\n"
             "Content-Type: text/plain; charset=utf-8\r\n"
             "Connection: close\r\n"
             "\r\n"
             "%s\n", durum, mesaj);
    yolla(fd, metin);
    printf("[hata: %s]\n", durum);
}

/*tarayıcının adres kodlamasını geri alır: '+' → boşluk, "%XX" → XX onaltılık sayısının baytı*/
/*sonuç hep girdiden kısa ya da eşit olduğu için aynı dizinin üstüne yazıyoruz:*/
/*i okuma yeri, y yazma yeri; i hep y'nin önünde olduğundan okunmamış bir şeyin üstüne yazılmıyor*/
void url_coz(char s[])
{
    int y = 0;

    for (int i = 0; s[i] != '\0'; i++)
    {
        int deger;
        int okunan;

        if (s[i] == '+')
        {
            s[y] = ' ';
            y++;
        }
        else if (s[i] == '%' && sscanf(&s[i+1], "%2x%n", &deger, &okunan) == 1)
        {
            /*%2x: en fazla 2 haneli onaltılık sayı ("C3" → 195), %n: kaç karakter okundu*/
            s[y] = deger;
            y++;
            i += okunan;   //hex haneleri atla (döngünün i++'sı da %'yi atlıyor)
        }
        else
        {
            s[y] = s[i];   //sıradan harf (ya da arkası hex olmayan %): olduğu gibi
            y++;
        }
    }
    s[y] = '\0';
}

/*10.7: MSG_NOSIGNAL: karşı taraf bağlantıyı kapattıktan sonra send yaparsak Linux programa SIGPIPE*/
/*sinyali yollar ve bu sinyal varsayılan olarak programı öldürür. Yani sayfayı yüklenirken kapatan*/
/*biri bütün sunucuyu kapatabilirdi. Bu bayrakla send sadece -1 döndürüyor, sunucu çalışmaya devam ediyor*/
void yolla(int fd, char s[])
{
    send(fd, s, strlen(s), MSG_NOSIGNAL);
}

/*s'yi HTML'e güvenle koyar: tarayıcının "etiket" sanacağı karakterleri adlarıyla yazar.*/
/*örnek: cevap "<b>merhaba</b>" ise tarayıcı kalın "merhaba" değil, harfi harfine "<b>merhaba</b>" gösterir.*/
/*bunu yapmasaydık biri cevap olarak <script>...</script> öğretip sayfayı açan herkesin tarayıcısında kod çalıştırabilirdi (XSS)*/
void yolla_kacisli(int fd, char s[])
{
    char cikti[CEVAP_BOYUT * 6];   //en kötü durumda her harf 6 karaktere çıkar (" → &quot;)
    int y = 0;

    for (int i = 0; s[i] != '\0'; i++)   //url_coz'daki gibi: i okuma yeri, y yazma yeri
    {
        char *yerine = NULL;
        if (s[i] == '<')       yerine = "&lt;";
        else if (s[i] == '>')  yerine = "&gt;";
        else if (s[i] == '&')  yerine = "&amp;";
        else if (s[i] == '"')  yerine = "&quot;";
        else if (s[i] == '\'') yerine = "&#39;";

        if (yerine != NULL)
        {
            strcpy(&cikti[y], yerine);
            y += strlen(yerine);
        }
        else
        {
            cikti[y] = s[i];
            y++;
        }
    }
    cikti[y] = '\0';
    yolla(fd, cikti);
}

/*"./test_updated sifre" ile çalışır: şifreyi sorar, yetkililer dosyasına yazılacak hash'i ekrana basar*/
int sifre_uret(void)
{
    char sifre[100];
    printf("şifre: ");
    fflush(stdout);   //"şifre: " \n ile bitmediği için hemen ekrana çıksın
    if (fgets(sifre, sizeof(sifre), stdin) == NULL)
    {
        return 1;
    }
    sifre[strcspn(sifre, "\n")] = '\0';

    /*crypt_gensalt: rastgele bir tuz (salt) üretir. Tuz sayesinde aynı şifreyi kullanan iki admin'in*/
    /*hash'leri farklı çıkar; biri hazır "şifre → hash" tablolarıyla şifreyi bulamaz. NULL = en iyi varsayılan yöntem*/
    char *tuz = crypt_gensalt(NULL, 0, NULL, 0);
    if (tuz == NULL)
    {
        perror("crypt_gensalt");
        return 1;
    }
    char *hash = crypt(sifre, tuz);
    if (hash == NULL || hash[0] == '*')   //crypt hata olunca "*" ile başlayan bir şey döndürür
    {
        perror("crypt");
        return 1;
    }

    printf("yetkililer dosyasında şifre satırını şununla değiştirin:\n%s\n", hash);
    return 0;
}
