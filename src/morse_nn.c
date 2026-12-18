#include "morse_nn.h"
#include <math.h>
#include <string.h>
#include "morse_weights.inc"
#define U 120
static float history[64][U];
static void mv(const struct matrix *m, const float *x, float *y)
{
    for(unsigned i=0;i<m->rows;i++) {
        float a=x[i]*m->scale;
        const int8_t *w=m->w+i*m->cols;
        for(unsigned j=0;j<m->cols;j++) y[j]+=a*w[j];
    }
}
static float sigmoid(float x) { return 1.0f/(1.0f+expf(-x)); }
static void dense(const struct matrix *m,const float *bias,const float *x,float *y,int act)
{
    memcpy(y,bias,m->cols*sizeof(float));mv(m,x,y);
    for(unsigned j=0;j<m->cols;j++) {
        if(act==1 && y[j]<0) y[j]=0;
        if(act==2) y[j]=tanhf(y[j]);
    }
}
static void step(const struct matrix *k,const struct matrix *r,const float *b,
                 const float *x,float *h,float *c)
{
    float gates[4*U];memcpy(gates,b,sizeof(gates));mv(k,x,gates);mv(r,h,gates);
    for(unsigned j=0;j<U;j++) {
        c[j]=sigmoid(gates[U+j])*c[j]+sigmoid(gates[j])*tanhf(gates[2*U+j]);
        h[j]=sigmoid(gates[3*U+j])*tanhf(c[j]);
    }
}
int morse_nn_predict(const uint8_t input[64],float logits[36])
{
    float h1[U]={0},c1[U]={0},h2[U]={0},c2[U]={0};
    float stem[33],conv_input[3];
    for(unsigned t=0;t<64;t++) {
        for(unsigned k=0;k<3;k++) conv_input[k]=t+k>=2 ? input[t+k-2]/255.0f : 0;
        stem[0]=input[t]/255.0f;
        dense(&local_features_kernel,B_local_features,conv_input,stem+1,1);
        step(&timing_lstm_1_kernel,&timing_lstm_1_recurrent,B_timing_lstm_1,stem,h1,c1);
        step(&timing_lstm_2_kernel,&timing_lstm_2_recurrent,B_timing_lstm_2,h1,h2,c2);
        memcpy(history[t],h2,sizeof(h2));
    }
    float sums[5][18]={{0}},mass[6]={0},avg[U]={0},maxima[U];
    for(unsigned j=0;j<U;j++) maxima[j]=-INFINITY;
    for(unsigned t=0;t<64;t++) {
        float p[6],f[17],total=0,peak=-INFINITY;
        dense(&ordinal_kernel,B_ordinal,history[t],p,0);
        for(unsigned i=0;i<6;i++) if(p[i]>peak) peak=p[i];
        for(unsigned i=0;i<6;i++) {p[i]=expf(p[i]-peak);total+=p[i];}
        for(unsigned i=0;i<6;i++) {p[i]/=total;mass[i]+=p[i]/64;}
        f[0]=input[t]/255.0f;
        dense(&slot_projection_kernel,B_slot_projection,history[t],f+1,2);
        for(unsigned i=0;i<5;i++) for(unsigned j=0;j<17;j++) sums[i][j]+=p[i+1]*f[j]/64;
        for(unsigned j=0;j<U;j++) {avg[j]+=history[t][j]/64;if(history[t][j]>maxima[j]) maxima[j]=history[t][j];}
    }
    float context[381],elements[15];
    for(unsigned i=0;i<5;i++) {
        sums[i][17]=mass[i+1];
        dense(&slot_embedding_kernel,B_slot_embedding,sums[i],context+24*i,1);
        dense(&elements_kernel,B_elements,context+24*i,elements+3*i,0);
    }
    memcpy(context+120,elements,sizeof(elements));memcpy(context+135,mass,sizeof(mass));
    memcpy(context+141,avg,sizeof(avg));memcpy(context+261,maxima,sizeof(maxima));
    float features[64];dense(&character_features_kernel,B_character_features,context,features,1);
    dense(&character_kernel,B_character,features,logits,0);
    int best=0;for(int i=1;i<36;i++) if(logits[i]>logits[best]) best=i;
    return best;
}
