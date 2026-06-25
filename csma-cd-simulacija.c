#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <pthread.h>
#include <sys/types.h>
#include <unistd.h>
#include <semaphore.h>
#include <math.h>

#define BROJ_RACUNARA (10)
#define DUZINA_TRANSMISIJE (10)    // milisekunde
#define UTIME_PROSLO_TRANS (1999)  // mikrosekunde
#define CEKAJ_TRANS_INTERVAL (10*1000)  // mikrosekunde

struct racunar_t {
    int stanje; // 0-transmituje, 1 - ceka na transmisiju, 2 - ceka na retransmisiju
    int k; // broj uzastopnih kolizija
};

struct magistrala_t {
    int pt; // pocetak transmisije u mikrosekundama
    int racunar; // id racunara koji je poceo transmisiju
    int brojac; // brojac okvira prenetih bez prekida kroz mrezu
} magistrala;

struct racunar_t racunari[BROJ_RACUNARA];

sem_t magistrala_sem;
sem_t sem_kreni;

ushort stop_signal = 0;
float rezultat;

void *racunar_nit(void* arg);
void *saobracajac_nit(void* arg);

int main(){
    magistrala.pt = 0;
    magistrala.racunar = -1;
    magistrala.brojac = 0;

    sem_init(&magistrala_sem, 0, 1);
    sem_init(&sem_kreni, 0, 0);

    pthread_t racunar_niti[BROJ_RACUNARA];
    int racunar_ids[BROJ_RACUNARA];
    for(int i = 0; i<BROJ_RACUNARA; i++){
        racunar_ids[i] = i;
        pthread_create(&racunar_niti[i], NULL, racunar_nit, (void*)&racunar_ids[i]);
    }

    pthread_t saobracajac;
    pthread_create(&saobracajac, NULL, saobracajac_nit, NULL);

    pthread_join(saobracajac, NULL);
    for(int i = 0; i<BROJ_RACUNARA; i++){
        pthread_join(racunar_niti[i], NULL);
    }

    sem_destroy(&magistrala_sem);
    sem_destroy(&magistrala_sem);

    printf("Iskoriscenje: %f\n", rezultat);

    return 0;
}

void *saobracajac_nit(void* arg){
    int global_zbir = 0;
    for(int i = 1; i<=60; i++){
        if(i==1){
            for(int j = 0; j<BROJ_RACUNARA; j++) sem_post(&sem_kreni);
        } // da sinhronizujem niti s pocetkom
        sleep(1);
        sem_wait(&magistrala_sem);
        global_zbir += magistrala.brojac;
        magistrala.brojac = 0;
        sem_post(&magistrala_sem);
    }
    stop_signal = 1;
    global_zbir += magistrala.brojac; // da pokupi ako je ostalo jos nesto
    rezultat = ((float)global_zbir)/6000;
    pthread_exit(NULL);
}

void *racunar_nit(void* arg){
    int id = *(int*)arg;
    racunari[id].k = 0;
    racunari[id].stanje = 1;
    sem_wait(&sem_kreni);

    struct timeval tv;

    while(!stop_signal){
        racunari[id].stanje = 1;
        int rand_cekanje = (rand() % 101) + 50;
        usleep(rand_cekanje * 1000);

        provera:
        if(stop_signal) break;

        gettimeofday(&tv, NULL);
        int trenutno_vreme = (tv.tv_sec%100) * 1000000 + tv.tv_usec;

        sem_wait(&magistrala_sem);

        if(magistrala.racunar == -1){
            //magistrala slobodna
            magistrala.racunar = id;
            magistrala.pt = trenutno_vreme;
            racunari[id].stanje = 0;
            sem_post(&magistrala_sem);

            int prekinut = 0;
            for(int i = 0; i < 10; i++){
                usleep(1000);

                sem_wait(&magistrala_sem);
                if(magistrala.racunar == -2){ // izazvana kolizija
                    prekinut = 1;
                    sem_post(&magistrala_sem);
                    break;
                }
                sem_post(&magistrala_sem);
            }

            sem_wait(&magistrala_sem);
            if(prekinut){
                racunari[id].k++;
                racunari[id].stanje = 2;
                magistrala.racunar = -1;
            }else{
                magistrala.brojac++;
                racunari[id].k = 0;
                racunari[id].stanje = 1;
                magistrala.racunar = -1;
            }
            sem_post(&magistrala_sem);

        }else{
            //magistrala zauzeta
            int vreme_od_pocetka = (trenutno_vreme - magistrala.pt) > 0 ? trenutno_vreme-magistrala.pt : (trenutno_vreme-magistrala.pt)+100000000;

            if(vreme_od_pocetka <= UTIME_PROSLO_TRANS || magistrala.racunar == -2){
                // kolizija, ili ju je ovaj racunar izazvao ili je naleteo na koliziju, svakako ide na eksponencijalno odstupanje (po uzoru na CSMA/CD jelte)
                magistrala.racunar = -2;
                racunari[id].stanje = 2;
                racunari[id].k++;
                sem_post(&magistrala_sem);

                int prekidi = (racunari[id].k > 10) ? 10 : racunari[id].k;
                int kasnjenje = rand() % (int)(pow(2, prekidi));
                usleep(kasnjenje*2*1000);
            }else{
                // cekanje na transmisiju
                sem_post(&magistrala_sem);
                usleep(CEKAJ_TRANS_INTERVAL);
                goto provera;
            }
        }
    }
    pthread_exit(NULL);
}
