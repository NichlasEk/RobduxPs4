/* Per-socket generation, independent of fd reuse. No addresses or payloads. */
#define FLOW_CAP 8192
struct Flow {
 int fd,kind;
 atomic_uint port,closed,errors,last_error,last_op,again,eof;
 atomic_uint_fast64_t rx,tx,last_rx,last_tx,error_at,changes;
};
static struct Flow flows[FLOW_CAP];
static atomic_uint flow_ids[FD_LIMIT],flow_count;
static _Atomic(FILE*) flow_output;
static unsigned long long reported[FLOW_CAP];
void cordial_flow_start(void){
 FILE* stream=fopen("/data/cordial-socket-activity.log","w");
 if(stream){fputs("FLOW version=1 clock=monotonic_us port=last_destination\n",stream);fflush(stream);atomic_store(&flow_output,stream);}
}
static unsigned flow_id(int fd){
 return fd>=0 && fd<FD_LIMIT ? atomic_load_explicit(&flow_ids[fd],memory_order_acquire):0;
}
static void flow_open(int fd,int kind){
 if(fd<0 || fd>=FD_LIMIT || !atomic_load(&flow_output))return;
 unsigned id=atomic_fetch_add(&flow_count,1)+1;
 if(id>=FLOW_CAP){atomic_store(&flow_ids[fd],0);return;}
 struct Flow* f=flows+id; f->fd=fd;f->kind=kind;atomic_store(&f->changes,1);
 atomic_store_explicit(&flow_ids[fd],id,memory_order_release);
}
static void flow_peer(unsigned id,const struct sockaddr* peer,size_t len){
 if(!id || !peer || len<4 || (peer->sa_family!=AF_INET && peer->sa_family!=AF_INET6))return;
 const unsigned char* p=(const unsigned char*)peer;
 unsigned port=((unsigned)p[2]<<8)|p[3];
 if(atomic_exchange(&flows[id].port,port)!=port)atomic_fetch_add(&flows[id].changes,1);
}
static void flow_note(unsigned id,unsigned op,int rc,int err,uint64_t now){
 if(!id)return;
 struct Flow* f=flows+id;
 if(rc<0){
  if(err==EAGAIN || err==EWOULDBLOCK || err==EINPROGRESS)atomic_fetch_add(&f->again,1);
  else{atomic_fetch_add(&f->errors,1);atomic_store(&f->last_error,err);atomic_store(&f->last_op,op);atomic_store(&f->error_at,now);}
 }else if(op==1 && rc>0){atomic_fetch_add(&f->rx,(unsigned)rc);atomic_store(&f->last_rx,now);}
 else if(op==2 && rc>0){atomic_fetch_add(&f->tx,(unsigned)rc);atomic_store(&f->last_tx,now);}
 else if(op==1 && rc==0)atomic_fetch_add(&f->eof,1);
 atomic_fetch_add(&f->changes,1);
}
void cordial_flow_report(void){
 FILE* out=atomic_load(&flow_output);if(!out)return;
 int saved=errno;unsigned count=atomic_load(&flow_count);
 uint64_t now=cordial_menu_profile_clock();
 for(unsigned id=1;id<=count && id<FLOW_CAP;++id){
  struct Flow* f=flows+id;unsigned long long changes=atomic_load(&f->changes);
  if(changes==reported[id])continue;
  reported[id]=changes;
  fprintf(out,"us=%llu id=%u fd=%d type=%s port=%u rx=%llu tx=%llu last_rx=%llu last_tx=%llu again=%u errors=%u errno=%u op=%u error_at=%llu zero_rx=%u closed=%u\n",
   (unsigned long long)now,id,f->fd,f->kind==SOCK_DGRAM?"udp":"tcp",atomic_load(&f->port),
   (unsigned long long)atomic_load(&f->rx),(unsigned long long)atomic_load(&f->tx),
   (unsigned long long)atomic_load(&f->last_rx),(unsigned long long)atomic_load(&f->last_tx),
   atomic_load(&f->again),atomic_load(&f->errors),atomic_load(&f->last_error),atomic_load(&f->last_op),
   (unsigned long long)atomic_load(&f->error_at),atomic_load(&f->eof),atomic_load(&f->closed));
 }
 if(count>=FLOW_CAP)fprintf(out,"flow_capacity_exceeded=%u\n",count-FLOW_CAP+1);
 fflush(out);errno=saved;
}
