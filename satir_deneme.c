#include <stdio.h>
#include <string.h>

struct satir_tampon {
    char veri[255];
    int dolu;
    int satir_no;
};

void parca_isle(struct satir_tampon *tampon,char parca[],int n);


int main(){

char parcalar[5][255] = {"merh","aba\nnas","ilsin\n","\0"};

struct satir_tampon t;
t.dolu = 0;
t.satir_no = 1;

for (int sayac = 0; sayac <= 2; sayac++)
    parca_isle(&t, parcalar[sayac], strlen(parcalar[sayac]));

return 0;

}


void parca_isle(struct satir_tampon *tampon,char parca[],int n)
{

for (int d=0;d < n;d++)
{
    if (parca[d] != '\n' && tampon->dolu < 254) 
    {
        tampon->veri[tampon->dolu] = parca[d];  
        tampon->dolu++;
    }
            
    else if (parca[d] == '\n') 
    {
        printf("%d.girdi = %s\n",tampon->satir_no,tampon->veri);
        tampon->veri[tampon->dolu] = '\0';
        tampon->dolu = 0;
        tampon->satir_no++;
    }
        
}

}
