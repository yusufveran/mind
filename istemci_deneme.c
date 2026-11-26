#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>

int satir_oku(int fd, char satir[], int boyut);
int cevap_oku(int fd);

int main(void)
{
    struct addrinfo ipucu, *liste, *p;
    /*adres bilgilerimiz bu struct'ta kayıtlı*/

    memset(&ipucu, 0,sizeof(ipucu));
    /*stuct içini temizliyoruz*/

    ipucu.ai_family = AF_UNSPEC;
    /*IPV4 ve IPV6 farketmez*/

    ipucu.ai_socktype = SOCK_STREAM;
    /*TCP protokolü*/

    int r = getaddrinfo("127.0.0.1","3490",&ipucu,&liste);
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
                

        if (connect(fd,p->ai_addr,p->ai_addrlen) == -1)
        {
            /*soketi porta bağlıyoruz şuan temelde sunucumuz oluştu*/

            perror("connect");
            close(fd);
            continue;
        }
        

        printf("bağlandı, fd=%d\n",fd);
        

        break;
    }

    freeaddrinfo(liste);

    if (p == NULL)
    {
    fprintf(stderr,"hicbirine baglanamadım\n");
    /*hata mesajı*/
    return 1;
    }

    char tampon[256];

    /*hoş geldin mesajı da bir cevap gibi geliyor: satırlar + boş satır*/
    if (cevap_oku(fd) <= 0)
    {
        printf("sunucu bağlantıyı kapattı\n");
        close(fd);
        return 1;
    }

    while (1)
    {
        printf("> ");
        fflush(stdout);   //"> "nin sonunda \n yok, beklemeden ekrana çıksın

        if (fgets(tampon,sizeof(tampon),stdin) == NULL)
        {
            break;   //Ctrl+D
        }
        send(fd,tampon,strlen(tampon),0);

        if (cevap_oku(fd) <= 0)   //0 = sunucu kapattı (ör. "çık"), -1 = hata
        {
            printf("sunucu bağlantıyı kapattı\n");
            break;
        }
    }

    close(fd);
    return 0;
}

/*sunucudan TEK satır okur (\n'ye kadar), \n'siz ve '\0' ile bitmiş halde satir'a yazar*/
/*1 = satır geldi, 0 = sunucu bağlantıyı kapattı, -1 = hata*/
/*recv'den her seferinde 1 bayt istiyoruz: böylece satırın ötesini hiç okumuyoruz, saklanacak artık kalmıyor*/
int satir_oku(int fd, char satir[], int boyut)
{
    int dolu = 0;

    while (1)
    {
        char c;
        int n = recv(fd, &c, 1, 0);   //&c: "gelen baytı c'nin içine yaz"
        if (n <= 0)
        {
            return n;
        }

        if (c == '\n')   //satır bitti
        {
            satir[dolu] = '\0';
            return 1;
        }

        if (dolu < boyut - 1)   //'\0'a yer kalsın; sığmayan harfler atılır (parca_isle'deki gibi)
        {
            satir[dolu] = c;
            dolu++;
        }
    }
}

/*sunucunun bir cevabını okuyup ekrana yazar: boş satır gelene kadar satır satır*/
/*1 = cevap bitti, 0/-1 = bağlantı koptu (satir_oku'dan)*/
int cevap_oku(int fd)
{
    char satir[512];

    while (1)
    {
        int s = satir_oku(fd, satir, sizeof(satir));
        if (s <= 0)
        {
            if (s == -1) perror("recv");
            return s;
        }

        if (satir[0] == '\0')   //boş satır = cevap bitti
        {
            return 1;
        }

        printf("%s\n", satir);
    }
}