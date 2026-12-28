//---------------------------------------------------------------------------------------------------------------------
/*!
   \brief Object Orientated Interface for Mongoose.
*/
//---------------------------------------------------------------------------------------------------------------------


/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include "mongoose_ooi.h"


/* -- Defines ------------------------------------------------------------- */
#define USER_AGENT                     "mgooi/" MG_VERSION "-1"  //use the latter number for the ooi version number

#define MONGOOSE_POLL_TIMEOUT_1MS      (portTICK_RATE_MS)
#define CONNECT_TIMEOUT_1MS            (10000 / MONGOOSE_POLL_TIMEOUT_1MS)
#define RX_TIMEOUT_1MS                 (10000 / MONGOOSE_POLL_TIMEOUT_1MS)
#define TX_TIMEOUT_1MS                 (10000 / MONGOOSE_POLL_TIMEOUT_1MS)

#define _TICK_1MS                      (portTICK_RATE_MS)
#define SNTP_TIMEOUT_1MS               (10000 / _TICK_1MS)
//#define SNTP_TIMEOUT_1S                (10)


#define EV_FLAG_ERROR                  (1u << MG_EV_ERROR)
#define EV_FLAG_POLL                   (1u << MG_EV_POLL)
#define EV_FLAG_RESOLVE                (1u << MG_EV_RESOLVE)
#define EV_FLAG_CONNECT                (1u << MG_EV_CONNECT)
#define EV_FLAG_ACCEPT                 (1u << MG_EV_ACCEPT)
#define EV_FLAG_READ                   (1u << MG_EV_READ)
#define EV_FLAG_WRITE                  (1u << MG_EV_WRITE)
#define EV_FLAG_CLOSE                  (1u << MG_EV_CLOSE)
#define EV_FLAG_HTTP_MSG               (1u << MG_EV_HTTP_MSG)
#define EV_FLAG_HTTP_CHUNK             (1u << MG_EV_HTTP_CHUNK)
#define EV_FLAG_WS_OPEN                (1u << MG_EV_WS_OPEN)
#define EV_FLAG_WS_MSG                 (1u << MG_EV_WS_MSG)
#define EV_FLAG_WS_CTL                 (1u << MG_EV_WS_CTL)
#define EV_FLAG_MQTT_CMD               (1u << MG_EV_MQTT_CMD)
#define EV_FLAG_MQTT_MSG               (1u << MG_EV_MQTT_MSG)
#define EV_FLAG_MQTT_OPEN              (1u << MG_EV_MQTT_OPEN)
#define EV_FLAG_SNTP_TIME              (1u << MG_EV_SNTP_TIME)
#define EV_FLAG_USER                   (1u << MG_EV_USER)

//some magic numbers
#define MAGIC_SEND_RECV_ARG            (0x24D577EA) //CRC32("MagicSendRecvArg_t")


/* -- Types --------------------------------------------------------------- */



/* -- (Module-)Global Variables ------------------------------------------- */
#if 1
static const char * const eventName[] =
{
   "EV_ERROR",       //0
   "EV_OPEN",        //1
   "EV_POLL",        //2
   "EV_RESOLVE",     //3
   "EV_CONNECT",     //4
   "EV_ACCEPT",      //5
   "EV_TLS_HS",      //6
   "EV_READ",        //7
   "EV_WRITE",       //8
   "EV_CLOSE",       //9
   "EV_HTTP_MSG",    //10
   "EV_HTTP_CHUNK",  //11
   "EV_WS_OPEN",     //12
   "EV_WS_MSG",      //13
   "EV_WS_CTL",      //14
   "EV_MQTT_CMD",    //15
   "EV_MQTT_MSG",    //16
   "EV_MQTT_OPEN",   //17
   "EV_SNTP_TIME",   //18
   "EV_USER"         //19
};
#endif




/* -- Function Prototypes ------------------------------------------------- */


/* -- Implementation ------------------------------------------------------ */

namespace Mongoose
{
   typedef struct
   {
      uint32_t magic; //CRC32("MagicSendRecvArg_t") = 0x24D577EA
      HttpConnection::ChunkSend_t send;
      HttpConnection::ChunkRecv_t recv;
      void * arg;
      uint32_t data[]; //more data
   } MagicSendRecvArg_t;




   int Manager::init(unsigned int taskPrio, unsigned int stackSize)
   {
      //create mutex for thread synchronization
      mutex = xSemaphoreCreateRecursiveMutex();
      if (mutex)
      {
         //install RTOS task
         int ok = xTaskCreate((TaskFunction_t)&Manager::loop, "MongooseManager", stackSize, this, taskPrio, &task);
         if (ok)
         {
            //init mongoose manager
            mg_mgr_init(&manager); //this will set dns server and timeout
            manager.userdata = this; //backwards pointer
            return 0;
         }
         //cleanup
         vSemaphoreDelete(mutex);
      }
      // printf("Mongoose::Manager::init() failed\r\n");
      return -1;
   }


   void Manager::loop(void * thiz)
   {
      // puts("Starting Mongoose-OOI Manager");
      ((Manager *)thiz)->_loop();
   }

   void Manager::_loop(void)
   {
      unlock(); //wait until init has completed
      while (1)
      {
         lock();
         mg_mgr_poll(&manager, portTICK_RATE_MS);
         unlock();

         //ensure to share cpu time. this gives the other task a chance to get the lock
         vTaskDelay(10 / portTICK_RATE_MS); //sleep 10ms (^= 1 tick)
      }
   }


   void Manager::lock()
   {
      xSemaphoreTakeRecursive(mutex, portMAX_DELAY);
   }

   void Manager::unlock()
   {
      xSemaphoreGiveRecursive(mutex);
   }



   Connection::Connection(Manager * manager, struct mg_connection * connection) : manager(manager), connection(connection)
   {
      connection->reference_cnt = 1; //i have a reference to the underlying mongoose connection!!!
      queue = xQueueCreate(8, sizeof(Event_t)); //create queue of depth 8, to store the event
   }


   Connection::~Connection()
   {
      //close mongoose connection (if still open)
      close();
      //conditional deletion of queue
      //Eg: Maybe the queue was moved into a HttpConnection, than it shall not be deleted here!
      if (queue)
      {
         vQueueDelete(queue);
      }
   }


   void Connection::eventHandler(struct mg_connection * connection, int event, void * data, void * thiz)
   {
   #if 0
      puts(eventName[event]);
   #endif

      (void)connection; //not needed, already available in Connection::connection
      if (thiz) //at the very first beginning thiz can be null!
      {
         ((Connection *)thiz)->_eventHandler(event, data);
         return;
      }
      // printf("Connection::eventHandler event %s (%d)\n", eventName[event], event);
   }


   void Connection::_eventHandler(int id, void * data)
   {
      // if (id != MG_EV_POLL) printf("Received event %s (%d)\n", eventName[id], id);
      if (id == MG_EV_CONNECT) //TCP connection established
      {
      #if MG_ENABLE_MBEDTLS || MG_ENABLE_OPENSSL || MG_ENABLE_CUSTOM_TLS
         if (connectParams->secure) //need to establish TLS channel?
         {
            struct mg_tls_opts opts = { 0 };
            if (connectParams->tlsRootCA)
            {
               //set root CA
               opts.ca = connectParams->tlsRootCA;
               //server name
               if (connectParams->url)
               {
                  opts.srvname = mg_url_host(connectParams->url); //if srvname is set, server name verification is enabled
                  //no server name verification is host is given by an an IPv4 address
                  struct mg_addr ipAddr;
                  if (mg_aton(opts.srvname, &ipAddr)) //if the url is "localhost" or an IP address (IPv4 or IPv6)
                  {
                     opts.srvname.ptr = NULL;
                     opts.srvname.len = 0;
                  }
               }
            }
            mg_tls_init(connection, &opts); //ATTENTION: this may take a lot of stack. Tests with wolfSSL showed ~100kB (because of the multi-presission integers sp_int)
         }
      #endif
      }
      else if (id == MG_EV_WRITE) //some data was written into the socket
      {
         //here i am using the data fields of the connection for some specific purpose
         MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)this->connection->data;
         if ((sra->magic == MAGIC_SEND_RECV_ARG) && (sra->send != nullptr))
         {
            mg_iobuf * const sendbuf = &this->connection->send;
            const int bufsize = (int)(sendbuf->size - sendbuf->len); //get remaining size in buffer
            if (bufsize > (MG_IO_SIZE / 2)) //adequat size free
            {
               const unsigned int len = sra->send(sra->arg, sendbuf->buf, bufsize);
               if (len > 0)
               {
                  sendbuf->len += len; //commit the data writen by the callback
               }
               else
               {
                  sra->send = nullptr; //do not invoke the handle any more!
                  /* do not drain here, because we are done with uploading data and waiting for a response ... */
               }
            }
         }
      }
      else if (id == MG_EV_HTTP_CHUNK) //some http payload data was received from the socket
      {
         //here i am using the data fields of the connection for some specific purpose
         MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)this->connection->data;
         if ((sra->magic == MAGIC_SEND_RECV_ARG) && (sra->recv != nullptr))
         {
            struct mg_http_message * msg = (struct mg_http_message *)data;
            const unsigned int chklen = msg->chunk.len; //for subsequent processing forward the chunk length as "data-argument"
            // ((char *)(msg->chunk.ptr))[chklen] = 0; //ensure zero termination of chunk - don't know if i can do this!!!
            data = (void *)((uintptr_t)chklen); //for subsequent processing forward the chunk length as "data-argument"
            sra->recv(sra->arg, (HttpConnection::Response *)msg); //invoke user callback to process the received data (res->chunk())
            mg_http_delete_chunk(connection, msg); //it is expected that the user has processed the data, as they will be dropped away now!
            if (chklen == 0) //last chunk ?
            {
               sra->recv = nullptr; //do not invoke the handle any more!
               sra->data[0] = ((HttpConnection::Response *)msg)->code(); //forward the http status code
            }
         }
      }
      else if (id == MG_EV_HTTP_MSG) //reception of a http message (response)
      {
         this->connection->immortal_http_msg = 1; //make msg "immortal" so that it is also available later for processing in task context
         this->connection->is_readable = 0; //when having an "immortal" http msg it is also necessary to stop further rx processing by lower-mongoose-layer
         struct mg_http_message * msg = (struct mg_http_message *)data;
         data = (void *)msg->message.len; //for subsequent processing not the message but the message length is expected as "data-argument"
      }
      else if (id == MG_EV_WS_OPEN)
      {
         struct mg_http_message * msg = (struct mg_http_message *)data;
         data = (void *)(intptr_t)((HttpConnection::Response *)msg)->code(); //forward the http status code
      }
      else if (id == MG_EV_WS_MSG)
      {
         //here i am using the data fields of the connection for some specific purpose
         MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)this->connection->data;
         if ((sra->magic == MAGIC_SEND_RECV_ARG) && (sra->recv != nullptr))
         {
            struct mg_ws_message * msg = (struct mg_ws_message *)data;
            WsConnection::MessageRecv_t recv = (WsConnection::MessageRecv_t)sra->recv;
            recv(sra->arg, (WsConnection::Message *)msg, connection); //invoke user callback to process the received message
         }
      }


      //forward event through queue
      if (queue)
      {
         Event_t event = { (uint32_t)id, data };
         /* int ok =*/ xQueueSendToBack(queue, &event, MONGOOSE_POLL_TIMEOUT_1MS); //queue should be big enough that we never has to wait. otherwise i dont want to lose events - so for now, i just use this timeout !?
         // if (ok 0= 0) printf("Failed to write to queue, Event %s lost!\r\n", eventName[id]);
      }
   }



   Connection * Manager::_connect(const char * url, const char * tlsRootCA, mg_connect_fn connector)
   {
      lock();
      struct mg_connection * mgc = connector(&manager, url, Connection::eventHandler, nullptr);
      if (mgc != nullptr)
      {
         const bool secure = Manager::isSecure(url);
         Connection::ConnectParams_t connectParams = { url, secure, tlsRootCA };
         Connection * connection = new Connection(this, mgc); //no error expected
         mgc->fn_data = (void *)connection; //set data passed (back) to the event handler
         connection->connectParams = &connectParams; //make connect params available in the event handler
         if (mgc->is_udp && !mgc->is_resolving) mg_call(mgc, MG_EV_CONNECT, NULL);; //we have probably missed the udp connect event... so fire it again!
         unlock();

         //wait for the connection to be established
         Connection::Event_t event;
         unsigned int timeout = 0;
         do
         {
            xQueueReceive(connection->queue, &event, portMAX_DELAY);
            // printf("Manager::_connect event %s (%d)\n", eventName[event.id], event.id);
            if (!secure && (event.id == MG_EV_CONNECT)) //for unencrypted connection we are done here
            {
               return connection;
            }
            if (secure && (event.id == MG_EV_TLS_HS)) //for tls connections we are done here
            {
               return connection;
            }
            if (event.id == MG_EV_POLL)
            {
               ++timeout;
               if (timeout > CONNECT_TIMEOUT_1MS)
               {
                  break;
               }
               continue;
            }
         } while ((1u << event.id) & (EV_FLAG_POLL | EV_FLAG_RESOLVE | EV_FLAG_CONNECT)); //continue (silently) on occurrance of any of that events
         // printf("Expected event CONNECT (3) but received %s (%d)\n", eventName[event.id], event.id);

         //failed to connect -> cleanup
         delete connection;
         return nullptr;
      }
      unlock();
      return nullptr;
   }



   //return number of sent bytes (not really sent, but pushed into the tx buffer)
   int Connection::send(const void * data, unsigned int len)
   {
      if (len > 0)
      {
         manager->lock();
         int cnt = mg_send(connection, data, len);
         manager->unlock();
         return cnt;
      }
      return 0;
   }


   int Connection::recv(void * buffer, unsigned int size)
   {
      if (size > 0)
      {
      _check_rx_buffer:
         if (connection->recv.len == 0) //no data present
         {
            //wait for rx event
            Event_t event;
            unsigned int timeout = 0;
            do
            {
               xQueueReceive(queue, &event, portMAX_DELAY);
               // printf("Connection::recv event %s (%d)\n", eventName[event.id], event.id);
               if (event.id == MG_EV_READ) //on success
               {
                  goto _check_rx_buffer;
               }
               if (event.id == MG_EV_WRITE)
               {
                  timeout = 0; //reset timeout
                  continue;
               }
               if (event.id == MG_EV_POLL)
               {
                  ++timeout;
                  if (timeout > RX_TIMEOUT_1MS)
                  {
                     break;
                  }
                  continue;
               }
            } while ((1u << event.id) & (EV_FLAG_POLL | EV_FLAG_WRITE)); //continue (silently) on occurrance of any of that events
            //fail
            //printf("Expected event READ (5) but received %s (%d)\n", eventName[event], event);
            return connection->is_closing ? -1 : -2;
         }

         //at this point, there is data in the rx buffer
         manager->lock();
         int cnt = connection->recv.len; //read again
         if (size >= (unsigned int)cnt) //user buffer big enough
         {
            memcpy(buffer, connection->recv.buf, cnt); //copy all available data
            connection->recv.len = 0; //reset buffer
         }
         else //user buffer too small
         {
            cnt = (int)size;
            memcpy(buffer, connection->recv.buf, cnt); //copy request data
            mg_iobuf_del(&connection->recv, 0, cnt); //move remaining data forward
         }
         manager->unlock();
         return cnt;
      }
      return connection->is_closing ? -1 : 0;
   }


   void Connection::close()
   {
      if (connection != nullptr) //connection may be already closed of was moved into a "sub-connection" like (HttpConnection). In this case, there is nothing to do!
      {
         manager->lock();
      #if 1 //send all outgoing data and close
         connection->is_draining = 1;
      #else //close immediatelly
         connection->is_closing = 1;
      #endif
         connection->fn = nullptr; //prevent further event callbacks
         connection->reference_cnt = 0;
         connection = nullptr;
         manager->unlock();
      }
   }


   int HttpConnection::request(const char * method, const char * url, const char * header,
      const void * body, unsigned int len)
   {
      int cnt;
      char port[8] = { 0 };
      struct mg_str host = mg_url_host(url);
      unsigned int p = mg_url_port(url);
      if (p) mg_snprintf(port, sizeof(port), ":%u", p);

      //assemble request
      manager->lock();

      //request line + host header
      cnt = mg_printf(connection,
         "%s %s HTTP/1.1\r\n" //method, ressource
         "Host: %.*s%s\r\n"   //host (len, ptr)
         "User-Agent: " USER_AGENT "\r\n"
         "Accept: */*\r\n"
         ,
         method, mg_url_uri(url),
         host.len, host.ptr, port
      );
      //additional headers
      if (header && header[0])
      {
         cnt += mg_send(connection, header, strlen(header));
      }
      //end of header
      cnt += mg_send(connection, "\r\n", 2); //end of header

      //body
      if (body && len)
      {
         cnt += mg_send(connection, body, len);
      }

      manager->unlock();
      return cnt;
   }



   int HttpConnection::request(const char * method, const char * url, const char * header, ChunkSend_t send, ChunkRecv_t recv, void * arg)
   {
      //send header
      manager->lock();
      int cnt = request(method, url, header, (void *)NULL, 0);
      if ((cnt > 0) && (send || recv)) //success
      {
         //the actual data transmission shall be done in the READ/WRITE event callback
         //therefore i have to pass the function pointers and the argument into the callback
         //i use the "data" memory (32 bytes) of the connection for this purpose
         //in order to be sure, that the data stored there are for MagicSendRecvArg_t, i set a magic in front of them
         MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)connection->data;
         sra->magic = MAGIC_SEND_RECV_ARG;
         sra->send = send;
         sra->recv = recv;
         sra->arg = arg;
      }
      manager->unlock();
      return cnt;
   }


#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
   int HttpConnection::request(const char * method, const char * url, const char * header, const ConstCjsonPtr& json)
   {
      int cnt = 0;
      struct mg_str host = mg_url_host(url);
      CjsonPtrStr body = json.toDynamicString(); //stringify json
      //port number
      char port[8] = { 0 };
      unsigned int p = mg_url_port(url);
      if (p) mg_snprintf(port, sizeof(port), ":%u", p);

      //assemble request
      manager->lock();

      //request line + host header
      cnt = mg_printf(connection,
         "%s %s HTTP/1.1\r\n"  //method, ressource
         "Host: %.*s%s\r\n"   //host (len, ptr)
         "User-Agent: " USER_AGENT "\r\n"
         "Accept: */*\r\n"
         ,
         method, mg_url_uri(url),
         host.len, host.ptr, port
      );

      //additional headers
      if (header && header[0])
      {
    	  cnt += mg_printf(connection, "%.*s", strlen(header), header);
      }
      //application/json + content length + end of header
      cnt += mg_printf(connection,
         "Content-Type: application/json\r\n"
         "Content-Length: %u\r\n"
         "\r\n"
         ,
         body.length()
      );

      //body
      if (body.length())
      {
         cnt += mg_send(connection, body.cstr(), body.length());
      }
      manager->unlock();
      return cnt;
   }
#endif


   int HttpConnection::recv(Response * response)
   {
      //wait for the complete reception of the data
      Event_t event;
      unsigned int timeout = 0;
      do
      {
         xQueueReceive(queue, &event, portMAX_DELAY);
         // if (event.id != MG_EV_POLL) printf("HttpConnection::recv event %s (%d)\n", eventName[event.id], event.id);

         if (event.id == MG_EV_HTTP_CHUNK) //a complete http response is present now
         {
            unsigned int chunkLen = (uintptr_t)event.data;
            if (chunkLen != 0)
            {
               continue;
            }
            //last chunk -> we can finish now!
            if (response != nullptr)
            {
               //zero out the entire response, as the respose was processed in the callback, and there is nothing more todo here!
               memset(response, 0, sizeof(Response));
            }
            //get/return the http status code
            MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)connection->data;
            sra->magic = 0; //ensure that MAGIC_xxx is clear
            return (int)sra->data[0]; //return http status code
         }
         if (event.id == MG_EV_HTTP_MSG) //a complete http response is present now
         {
            connection->data[0] = 0; //ensure that MAGIC_xxx is clear
            if (response == nullptr)
            {
               return atoi((char *)connection->recv.buf + 9); //just return the HTTP status code
            }
            //at this point, there is data in the rx buffer
            // manager->lock(); //lock shouldn't be needed here
            //parse received data into response object
            int status = 0;
            int cnt = mg_http_parse((char *)connection->recv.buf, connection->recv.len, response); //returns length of response status line + headers
            if (cnt > 0)
            {
               unsigned int msgLen = (uintptr_t)event.data;
               response->message.len = msgLen;
               unsigned int bodyLen = msgLen - (unsigned int)cnt;
               response->body.len = bodyLen;

               //add zero termination to message - this is automatically the zero termination for the body
                //don't care, i have reserved one extra byte in the mongose receive function for this purpose!
               char * msg = (char *)response->message.ptr; //remove constness
               msg[msgLen] = 0;
               //get http status code
               status = response->code();
            }
            // manager->unlock();
            return status;
         }
         if (event.id == MG_EV_READ)
         {
            timeout = 0; //reset timeout
            continue;
         }
         if (event.id == MG_EV_WRITE)
         {
            timeout = 0; //reset timeout
            continue;
         }
         if (event.id == MG_EV_POLL)
         {
            ++timeout;
            if (timeout > RX_TIMEOUT_1MS)
            {
               break;
            }
            continue;
         }
      } while ((1u << event.id) & (EV_FLAG_POLL | EV_FLAG_READ | EV_FLAG_WRITE | EV_FLAG_HTTP_CHUNK)); //continue (silently) on occurrance of any of that events
      // printf("Expected event HTTP_MSG (8) but received %s (%d)\n", eventName[event.id], event.id);
      connection->data[0] = 0; //ensure that MAGIC_xxx is clear
      return connection->is_closing ? -1 : -2;
   }



   //return 1 if timesampe receive
   //otherwise 0
   int Manager::sntp_get_time(const char * url, struct timeval * tv)
   {
      //create semaphore for synchronization
      void * semaphore = xSemaphoreCreateBinary(); //initial, the semaphore is not available
      if (semaphore == nullptr) return 0;

      //define arguments passed into lambda function
      typedef struct
      {
         void * semaphore;
         struct timeval * tv;
         int error;
      } args_t;
      args_t args =
      {
         semaphore,
         tv,
         0
      };

      //connect
      lock();
      struct mg_connection * mgc = mg_sntp_connect(&manager, url,
         //lambda function to handle callback
         [](struct mg_connection * connection, int event, void * data, void * args)
         {
            // printf("sntp_get_time::lambda event %s (%d)\n", eventName[event], event);
            if (event == MG_EV_ERROR)
            {
               args_t * _args = (args_t *)args;
               _args->error = 1;
               xSemaphoreGive(_args->semaphore); //release semaphore
            }
            else if (event == MG_EV_SNTP_TIME)
            {
               args_t * _args = (args_t *)args;
               uint64_t millis = *((uint64_t *)data);
               _args->tv->tv_sec = (time_t)(millis / 1000);
               _args->tv->tv_usec = 0;
               xSemaphoreGive(_args->semaphore); //release semaphore
            }
         },
         &args
      );
      if (mgc != nullptr) mgc->reference_cnt = 1; //don't delete the (lower) mongoose connection until i clear this flag again
      unlock();

      //request successfully sent?
      int ok = 0;
      if (mgc != nullptr)
      {
         //wait for response
         ok = xSemaphoreTake(semaphore, SNTP_TIMEOUT_1MS);
         //now its time to say goodby ...
         mgc->fn = nullptr; //prevent further event callbacks
         // mgc->is_closing = 1;
         mgc->reference_cnt = 0;
      }
      vSemaphoreDelete(semaphore);

      //return status
      return (ok && (args.error == 0)) ? 1 : 0; //if there was no error -> timestamp was received return 1; otherwise return 0
   }



   int Manager::setOneshotTimer(unsigned int delay1ms, Manager::Timer_t timer, void * arg)
   {
      struct mg_timer * t = (struct mg_timer *)malloc(sizeof(struct mg_timer));
      if (t != nullptr)
      {
         mg_timer_init(&this->manager, t, delay1ms, MG_TIMER_FREE_HEAP_AUTOMATICALLY, timer, arg);
         return 0;
      }
      return -1; //malloc failed
   }


   int Manager::setCyclicTimer(unsigned int cycle1ms, Manager::Timer_t timer, void * arg)
   {
      struct mg_timer * t = (struct mg_timer *)malloc(sizeof(struct mg_timer));
      if (t != nullptr)
      {
         mg_timer_init(&this->manager, t, cycle1ms, MG_TIMER_REPEAT | MG_TIMER_FREE_HEAP_AUTOMATICALLY, timer, arg);
         return 0;
      }
      return -1; //malloc failed
   }







   HttpServer::HttpServer(Manager * manager, struct mg_connection * connection) : manager(manager), connection(connection)
   {
      routes = nullptr;
      memset(&serveDirectory, 0, sizeof(serveDirectory));
      // permissionMask = (1u<<0); //init with permission level 0
      cert = nullptr;
      privateKey = nullptr;
   }


   HttpServer::~HttpServer()
   {
      manager->lock();
      //delete the installed routes
      Route * route = routes;
      while (route)
      {
         Route * current = route;
         route = current->next;
         delete current;
      }
      //close connection
      connection->is_closing = 1;
      manager->unlock();
   }


   //install a http server, that listens to the given port
   HttpServer * Manager::http_listen(unsigned int port, const char * cert, const char * privateKey)
   {
      //setup url
      char url[32];
      snprintf(url, sizeof(url), "0.0.0.0:%u", port); //any IP, given port

      lock();
      struct mg_connection * mgc = mg_http_listen(&manager, url, HttpServer::eventHandler, nullptr);
      if (mgc != nullptr)
      {
         HttpServer * server = new HttpServer(this, mgc); //no error expected
         mgc->fn_data = (void *)server; //set data passed (back) to the event handler
         server->cert = cert;
         server->privateKey = privateKey;
         unlock();
         return server;
      }
      unlock();
      return nullptr;
   }



   void HttpServer::serveStatic(const char * directory /*, unsigned int permission*/)
   {
      manager->lock();
      if (directory && (directory[0] == '/')) ++directory; //for some internal reasons, the path must not start with a slash -> skip it
      serveDirectory.opts.root_dir = directory;
      // serveDirectory.opts.permission = permission;
      manager->unlock();
   }


   //route can be a regex expression
   void HttpServer::addHandler(const char * method, const char * url, unsigned int flags, RequestHandler_t handler, void * arg)
   {
      manager->lock();
      //add new route to the (front of) linked list
      Route * r = new Route(method, url, flags, handler, arg);
      r->next = routes;
      routes = r;
      manager->unlock();
   }


#if 0
   void HttpServer::setPermissionLevel(unsigned int level)
   {
      //permissionMask = (1u << level);
      permissionMask = level;
   }
#endif


   void HttpServer::eventHandler(struct mg_connection * connection, int event, void * data, void * thiz)
   {
      if (event == MG_EV_ACCEPT) //TCP connection accepted
      {
      #if MG_ENABLE_MBEDTLS || MG_ENABLE_OPENSSL || MG_ENABLE_CUSTOM_TLS
         HttpServer * thizz = (HttpServer *)thiz;
         if (thizz->cert && thizz->privateKey) //need to establish TLS channel?
         {
            struct mg_tls_opts opts = { 0 };
            opts.cert = thizz->cert;
            opts.certkey = thizz->privateKey;
            mg_tls_init(connection, &opts); //ATTENTION: this may a lot of stack. Tests with wolfSSL showed ~100kB (because of the multi-presission integers sp_int)
         }
      #endif
      }
      else if ((event == MG_EV_HTTP_CHUNK) || (event == MG_EV_HTTP_MSG))
      {
         Request * req = (Request *)data;
         bool isChunk = (event == MG_EV_HTTP_CHUNK);
         if (!isChunk)
         {
            //add zero termination to message - this is automatically the zero termination for the body
               //don't care, i have reserved one extra byte in the mongose receive function for this purpose!
            char * msg = (char *)req->message.ptr; //remove constness
            msg[req->message.len] = 0;
         }
      #if 0 //not sure if i can zero terminat the chunk
         else
         {
            char * msg = (char *)req->chunk(); //remove constness
            unsigned chklen = req->chklen();
            msg[chklen] = 0;
         }
      #endif

         //forward request
         ((HttpServer *)thiz)->requestHandler(connection, req, isChunk);
         return;
      }
      else if (event == MG_EV_WRITE) //some data was written into the socket
      {
         //here i am using the data fields of the connection for some specific purpose
         MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)connection->data;
         if ((sra->magic == MAGIC_SEND_RECV_ARG) && (sra->send != nullptr))
         {
            mg_iobuf * const sendbuf = &connection->send;
            const int bufsize = (int)(sendbuf->size - sendbuf->len); //get remaining size in buffer
            if (bufsize > (MG_IO_SIZE / 2)) //adequat size free
            {
               const unsigned int len = sra->send(sra->arg, sendbuf->buf, bufsize);
               if (len > 0)
               {
                  sendbuf->len += len; //commit the data writen by the callback
               }
               else
               {
                  sra->send = nullptr; //do not invoke the handle any more!
                  connection->is_draining = 1; //instruct mongoose to close the connection after all data was sent
               }
            }
         }
      }
      // printf("HttpServer::eventHandler event %s (%d)\n", eventName[event], event);
   }

   void HttpServer::requestHandler(struct mg_connection * connection, Request * request, bool isChunk)
   {
      // printf("Handle %s request for %.*s\r\n", isChunk ? "chunked" : "complete", (unsigned int)request->url()->len, request->url()->ptr);

      //prevent double response
      if (connection->is_draining) return; //this is a hack? to prevent double response


      //check if there is a route handler
      //loop through the installed list of routes
      Route * route = routes;
      while (route)
      {
         if (route->match(request)) //method and url match
         {
            const bool chunkFlag = ((route->flags & HANDLER_FLAGS_RECV_CHUNKED) != 0);
            if (isChunk != chunkFlag) return; //do not handle incomplete requests unless HANDLER_FLAGS_RECV_CHUNKED is set!
            // if (route->permission & permissionMask) //permission granted?
            {
               //executed handler
               route->handler(route->arg, request, (Response *)connection, route);
               if (isChunk) mg_http_delete_chunk(connection, request); //it is assumed, that the chunk data was processed by the handler
               return;
            }
         }
         //try next route
         route = route->next;
      }
      //do not handle incomplete requests
      unsigned int len = request->chklen();
      if (len)
      {
         mg_http_delete_chunk(connection, request); //we can delete the chunk data, as nobody is interessted in
         return;
      }

      //at this point the entire request was received, but there was no proper handler
      if (serveDirectory.opts.root_dir && !isChunk) //static file server enabled?
      {
         if ((mg_vcasecmp(request->methode(), "HEAD") == 0) || (mg_vcasecmp(request->methode(), "GET") == 0))
         {
            mg_http_serve_dir(connection, request, &serveDirectory.opts); //serve static files
            return;
         }
      }

      //404 - not found
      if (!isChunk ||
          (mg_vcasecmp(request->methode(), "PUT") == 0) ||
          (mg_vcasecmp(request->methode(), "POST") == 0) ||
          (mg_vcasecmp(request->methode(), "PATCH") == 0)
         )
      {
         ((Response *)connection)->reply(Response::STATUS_404_NOT_FOUND);
      }
   }



   bool HttpServer::Route::match(Request * request)
   {
      if (mg_vcasecmp(&request->method, method) != 0) return false; //correct method
      return mg_http_match_uri(request, url); //correct url
   }


   //Get path parameter (matched by '*' or '#' of route url) into the buffer (of given size); return buffer on success, nullptr otherwise
   //Route url is expected to be something like
   // - "/update/*"
   // - "/foo/bar/#"
   //
   //Example:
   // - A request url of "/update/42" with a route "/update/*" shall return with buffer content "42"
   // - A request url of "/foo/bar/hello/world" with a route "/foo/bar/#" shall return with buffer content "hello/world"
   char * HttpServer::Request::param(const HttpServer::Route * route, char * buffer, unsigned int size)
   {
      if (size == 0)
      {
         return nullptr;
      }

      size_t len = uri.len;
      const char * url = uri.ptr;
      const char * rout = route->getUrl();

      *buffer = 0; //ensure zero termination
      //skip the chars, which are identical in request url and route
      while ((len > 0) && (*url == *rout))
      {
         ++url;
         ++rout;
         --len;
      }
      //special check if request url ended with a '*' or '#'
      if (len == 0)
      {
         if ((url[-1] == '*') || (url[-1] == '#'))
         {
            --url;
            --rout;
            ++len;
         }
      }
      //check if we ended at a '*' or '#' in the route url
      if ((len > 0) && ((*rout == '*') || (*rout == '#')))
      {
         //we obviously matched the parameter
         //copy the rest of the request url into the buffer
         size_t i = 0;
         while ((len > 0) && (size > 0))
         {
            buffer[i++] = *url++;
            --len;
            --size;
         }
         buffer[i] = 0; //add zero termination
         return buffer;
      }
      return nullptr;
   }


#if 0
   //get value of query parameter
   const struct mg_str * HttpServer::Request::query_(const char * key, struct mg_str * val)
   {
      //convert key into a mg_str
      struct mg_str needle;
      needle.ptr = key;
      needle.len = strlen(key);

      //find key in query
      const char * finding;
      struct mg_str haystack = query; //make modifyable copy of query
      while ((finding = mg_strstr(haystack, needle)) != nullptr)
      {
         //check if the finding is really the key of a query parameter (preceeded by '?' or '&' and followed by '=')
         if (((finding[-1] == '?') || (finding[-1] == '&')) //[?|&]key=
             && (finding[needle.len] == '='))
         {
            finding += (needle.len + 1); //skip "key="
            val->ptr = finding;
            //get length of value (terminated by '&' or ' ')
            const char * it = finding;
            const char * end = query.ptr + query.len;
            unsigned int len = 0;
            while (it < end)
            {
               const int c = *it;
               if (c == '&') break;
               if (c == ' ') break;
               ++len;
               ++it;
            }
            val->len = len;
            return val;
         }
         //try next - adjust haystack
         haystack.len -= (finding - haystack.ptr); //reduce the length of the remaining haystack
         haystack.ptr = finding; //set start of haystack
      }
      //not found
      val->ptr = nullptr;
      val->len = 0;
      return nullptr;
   }
#endif

   //get value of query parameter, url-decoded into the buffer (of given size);
   //return buffer on success, nullptr otherwise
   char * HttpServer::Request::query_(const char * key, char * buffer, unsigned int size)
   {
      int len = mg_http_get_var(&query, key, buffer, size);
      if (len < 0) len = 0;
      buffer[len] = 0; //ensure zero termination
      return (len > 0) ? buffer : nullptr;
   }


   const char * HttpServer::Response::getStatusByCode(uint32_t code)
   {
      static const struct
      {
         uint32_t code;
         const char * status;
      } lookup[] =
      {
         { 200, STATUS_200_OK                      },
         { 201, STATUS_201_CREATED                 },
         { 202, STATUS_202_ACCEPTED                },
         { 301, STATUS_301_MOVED_PERMANENTLY       },
         { 302, STATUS_302_FOUND                   },
         { 400, STATUS_400_BAD_REQUEST             },
         { 401, STATUS_401_UNAUTHORIZED            },
         { 403, STATUS_403_FORBIDDEN               },
         { 404, STATUS_404_NOT_FOUND               },
         { 406, STATUS_406_NOT_ACCEPTABLE          },
         { 409, STATUS_409_CONFLICT                },
         { 409, STATUS_409_CONFLICT                },
         { 416, STATUS_416_RANGE_NOT_SATISFIABLE   },
         { 500, STATUS_500_INTERNAL_SERVER_ERROR   },
         { 501, STATUS_501_NOT_IMPLEMENTED         },
         { 503, STATUS_503_SERVICE_UNAVAILABLE     },
         { 504, STATUS_504_GATEWAY_TIMEOUT         },
         { 900, STATUS_900_UNDEFINED               },
      };
      //find in lookup table
      for (uint32_t i = 0; i < (sizeof(lookup) / sizeof(lookup[0])); i++)
      {
         if (lookup[i].code == code)
         {
            return lookup[i].status;
         }
      }

      //use "mg_connection.data" as buffer
      snprintf(data, sizeof(data), "%u Status %u", code, code); //return a status code like "123 Status 123"
      return data;
   }



   const char * HttpServer::Response::getContentTypeByFileExtension(const char * filename)
   {
      struct mg_str f;
      f.ptr = filename;
      f.len = strlen(filename);
      return mg_guess_content_type(&f);
   }



   int HttpServer::Response::reply(const char * status, const char * header, const void * body, unsigned int len)
   {
      int cnt;
      //status line
      cnt = mg_printf(this, "HTTP/1.1 %s\r\n", status);
      //additional headers
      if (header && header[0])
      {
         cnt += mg_send(this, header, strlen(header));
      }
      //special handling for neither header nor body
      if (!header && !body)
      {
         cnt += mg_send(this, HEADER_ACCESS_CONTROL_CORS_CONTENT_LENGTH_0, strlen(HEADER_ACCESS_CONTROL_CORS_CONTENT_LENGTH_0));
      }
      //end of header
      cnt += mg_send(this, "\r\n", 2); //end of header
      //body
      if (body && len)
      {
         cnt += mg_send(this, body, len); //end of header
      }
      //instruct mongoose to close the connection after all data was sent
      this->is_draining = 1;
      return cnt;
   }


   int HttpServer::Response::reply(const char * status, const char * header, ChunkSend_t send, void * arg)
   {
      int cnt = reply(status, header);
      if ((cnt > 0) && send) //success
      {
         this->is_draining = 0; //clear this flag again, as more data will be provided by the callback

         //the actual data transmission shall be done in the WRITE event callback
         //therefore i have to pass the function pointers and the argument into the callback
         //i use the "data" memory (32 bytes) of the connection for this purpose
         //in order to be sure, that the data stored there are for MagicSendRecvArg_t, i set a magic in front of them
         MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)this->data;
         sra->magic = MAGIC_SEND_RECV_ARG;
         sra->send = send;
         sra->recv = nullptr;
         sra->arg = arg;
      }
      return cnt;
   }


#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
   int HttpServer::Response::reply(const char * status, const char * header, const ConstCjsonPtr& json)
   {
      CjsonPtrStr body = json.toDynamicString(); //stringify json
      int cnt;

      //status line
      cnt = mg_printf(this, "HTTP/1.1 %s\r\n", status);
      //additional headers
      if (header && header[0])
      {
         cnt += mg_send(this, header, strlen(header));
      }
      //application/json + content length + end of header
      cnt += mg_printf(this,
         MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
         "Content-Type: application/json\r\n"
         "Content-Length: %u\r\n"
         "\r\n"
         ,
         body.length()
      );
      //body
      if (body.length())
      {
         cnt += mg_send(this, body.cstr(), body.length()); //end of header
      }
      //instruct mongoose to close the connection after all data was sent
      this->is_draining = 1;
      return cnt;
   }
#endif


   int HttpServer::Response::replyText(const char * text)
   {
      //create header
      char header[128];
      unsigned int len = strlen(text);
      snprintf(header, sizeof(header),
         MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
         "Content-Type: text/plain\r\n"
         "Content-Length: %u\r\n"
         ,
         len
      ); //takes at most 54 bytes
      //send reply
      return reply(STATUS_200_OK, header, text, len);
   }



   int WsConnection::open(const char * url, const char * header, MessageRecv_t _recv, void * arg)
   {
      int cnt;
      char nonce[16];
      char key[30];

      manager->lock();

      //message reception is done in the MG_EV_WS_MSG event callback
      //therefore i have to pass the function pointers and the argument into the callback
      //i use the "data" memory (32 bytes) of the connection for this purpose
      //in order to be sure, that the data stored there are for MagicSendRecvArg_t, i set a magic in front of them
      MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)connection->data;
      sra->magic = MAGIC_SEND_RECV_ARG;
      sra->send = nullptr;
      sra->recv = (HttpConnection::ChunkRecv_t)_recv;
      sra->arg = arg;


      //assemble request
      struct mg_str host = mg_url_host(url);
      mg_random(nonce, sizeof(nonce));
      mg_base64_encode((unsigned char *)nonce, sizeof(nonce), key);

      //port number
      char port[8] = { 0 };
      unsigned int p = mg_url_port(url);
      if (p) mg_snprintf(port, sizeof(port), ":%u", p);

      //request line + headers
      cnt = mg_printf(connection,
         "GET %s HTTP/1.1\r\n" //ressource
         "Host: %.*s%s\r\n"   //host (len, ptr)
         "User-Agent: " USER_AGENT "\r\n"
         "Accept: */*\r\n"
         "Upgrade: websocket\r\n"
         "Connection: Upgrade\r\n"
         "Sec-WebSocket-Version: 13\r\n"
         "Sec-WebSocket-Key: %s\r\n"
         ,
         mg_url_uri(url),
         host.len, host.ptr, port,
         key
      );
      //additional headers
      if (header && header[0])
      {
         cnt += mg_send(connection, header, strlen(header));
      }
      //end of header
      cnt += mg_send(connection, "\r\n", 2); //end of header

      //install protocol handler
      connection->pfn = mg_ws_cb;
      connection->pfn_data = NULL;

      manager->unlock();


      //wait for the connection to be established
      Connection::Event_t event;
      unsigned int timeout = 0;
      do
      {
         xQueueReceive(queue, &event, portMAX_DELAY);
         if (event.id == MG_EV_WS_OPEN) //on success
         {
            manager->lock();
            vQueueDelete(queue);
            queue = nullptr; //stop receiving events through the queue
            manager->unlock();
            return (int)(intptr_t)event.data;
         }
         if (event.id == MG_EV_POLL)
         {
            ++timeout;
            if (timeout > RX_TIMEOUT_1MS)
            {
               break;
            }
            continue;
         }
      } while ((1u << event.id) & (EV_FLAG_POLL | EV_FLAG_READ | EV_FLAG_WRITE)); //continue (silently) on occurrance of any of that events
      connection->data[0] = 0; //ensure that MAGIC_xxx is clear
      return connection->is_closing ? -1 : -2;
   }


   WsConnection * WsConnection::open(HttpServer::Request * request, HttpServer::Response * response, MessageRecv_t _recv, void * arg) //server side open - called by webserver
   {
      WsConnection * ws = new WsConnection(response);
      if (ws)
      {
         //exchange the event handler
         response->fn_data = ws;
         response->fn = Connection::eventHandler;

         //message reception is done in the MG_EV_WS_MSG event callback
         //therefore i have to pass the function pointers and the argument into the callback
         //i use the "data" memory (32 bytes) of the connection for this purpose
         //in order to be sure, that the data stored there are for MagicSendRecvArg_t, i set a magic in front of them
         MagicSendRecvArg_t * const sra = (MagicSendRecvArg_t *)response->data;
         sra->magic = MAGIC_SEND_RECV_ARG;
         sra->send = nullptr;
         sra->recv = (HttpConnection::ChunkRecv_t)_recv;
         sra->arg = arg;

         //reply to upgrade
         mg_ws_upgrade(response, request, Mongoose::HttpServer::Response::HEADER_ACCESS_CONTROL_CORS);
      }
      return ws;
   }


   int WsConnection::send(const void * data, unsigned int len, Message::Type_t type)
   {
      if ((type == Message::TYPE_TEXT) && (len == 0))
      {
         len = strlen((const char *)data);
      }

      manager->lock();
      int cnt = mg_ws_send(connection, data, len, type);
      manager->unlock();
      return cnt;
   }


   int WsConnection::send(struct mg_connection * connection, const void * data, unsigned int len, Message::Type_t type)
   {
      if ((type == Message::TYPE_TEXT) && (len == 0))
      {
         len = strlen((const char *)data);
      }

      Mongoose::Manager * manager = (Mongoose::Manager *)connection->mgr->userdata;
      manager->lock();
      int cnt = mg_ws_send(connection, data, len, type);
      manager->unlock();
      return cnt;
   }






   SseConnection * SseConnection::open(HttpServer::Response * response) //server side open - called by webserver
   {
      SseConnection * sse = new SseConnection(response);
      if (sse)
      {
         //establish event-stream
         response->reply(200,
            MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
            "Content-Type: text/event-stream\r\n"
            "Content-Control: no-cache\r\n"
            "Connection: keep-alive\r\n"
         );
         //clear drainging flag, to keep connection open
         response->is_draining = 0; //reply() will set the draining flag, to close connection after all data was sent. Undo this!
      }
      return sse;
   }


   //note: text must not contain newlines
   int SseConnection::send(const char * text)
   {
      int cnt = 0;
      //assemble request
      manager->lock();
      cnt  = mg_send(connection, "data:", 5);
      cnt += mg_send(connection, text, strlen(text));
      cnt += mg_send(connection, "\r\n\r\n", 2+2);
      manager->unlock();
      return cnt;
   }



   MqttClient::MqttClient(Manager * manager, StateChange_t callback, void * arg)
    : manager(manager), connection(nullptr), callback(callback), arg(arg), _state(STATE_IDLE),
      connectMs(0), lastTxMs(0), lastRxMs(0), keepalive(60), connectTimeout(10)
   {
   }


   MqttClient::~MqttClient()
   {
      manager->lock();
      close();
      manager->unlock();
   }


   //detach from the mongoose connection and close it (no more events are received from it)
   void MqttClient::close()
   {
      if (connection)
      {
         connection->fn = nullptr;
         connection->fn_data = nullptr;
         connection->is_closing = 1;
         connection = nullptr;
      }
      _state = STATE_IDLE;
   }


   void MqttClient::setState(State_t state, int reason)
   {
      _state = state;
      if (callback) callback(arg, state, reason);
   }


   int MqttClient::connect(const Options_t * opts)
   {
      struct mg_mqtt_opts mo;
      memset(&mo, 0, sizeof(mo));
      if (opts->clientId) mo.client_id = mg_str(opts->clientId);
      if (opts->user) mo.user = mg_str(opts->user);
      if (opts->password) mo.pass = mg_str(opts->password);
      if (opts->willTopic && opts->willMessage)
      {
         mo.topic = mg_str(opts->willTopic);
         mo.message = mg_str(opts->willMessage);
         mo.retain = opts->willRetain;
      }
      mo.version = 4; //MQTT 3.1.1
      mo.clean = true;
      keepalive = opts->keepalive ? opts->keepalive : 60;
      connectTimeout = opts->connectTimeout ? opts->connectTimeout : 10;
      mo.keepalive = keepalive;

      manager->lock();
      close(); //close existing connection (without notification)
      //the login packet is queued in the send buffer immediately; the strings in opts are not referenced afterwards
      connection = mg_mqtt_connect(&manager->manager, opts->url, &mo, &MqttClient::eventHandler, this);
      const uint64_t now = mg_millis();
      connectMs = lastTxMs = lastRxMs = now;
      _state = connection ? STATE_CONNECTING : STATE_IDLE;
      manager->unlock();
      return connection ? 0 : -1;
   }


   void MqttClient::disconnect()
   {
      manager->lock();
      if (connection)
      {
         if (_state == STATE_CONNECTED)
         {
            struct mg_mqtt_opts mo;
            memset(&mo, 0, sizeof(mo));
            mg_mqtt_disconnect(connection, &mo);
            connection->fn = nullptr;
            connection->fn_data = nullptr;
            connection->is_draining = 1; //close after the DISCONNECT has been sent
            connection = nullptr;
            _state = STATE_IDLE;
         }
         else
         {
            close();
         }
      }
      manager->unlock();
   }


   int MqttClient::publish(const char * topic, const void * message, unsigned int len, bool retain)
   {
      int result = -1;
      manager->lock();
      if (connection && (_state == STATE_CONNECTED))
      {
         if (connection->send.len > SEND_BUFFER_LIMIT)
         {
            result = -2; //connection stalls: drop the message instead of filling the heap
         }
         else
         {
            struct mg_mqtt_opts mo;
            memset(&mo, 0, sizeof(mo));
            mo.topic = mg_str(topic);
            mo.message = mg_str_n((const char *)message, len);
            mo.qos = 0;
            mo.retain = retain;
            mg_mqtt_pub(connection, &mo);
            lastTxMs = mg_millis();
            result = 0;
         }
      }
      manager->unlock();
      return result;
   }


   void MqttClient::eventHandler(struct mg_connection * connection, int event, void * data, void * thiz)
   {
      if (thiz) ((MqttClient *)thiz)->_eventHandler(connection, event, data);
   }


   //called in the mongoose task (lock held)
   void MqttClient::_eventHandler(struct mg_connection * c, int event, void * data)
   {
      if (c != connection) return; //event of an old connection

      switch (event)
      {
      case MG_EV_POLL:
      {
         const uint64_t now = *(const uint64_t *)data;
         if (_state == STATE_CONNECTING)
         {
            if ((now - connectMs) > (1000u * connectTimeout))
            {
               MG_ERROR(("%lu MQTT connect timeout", c->id));
               close();
               setState(STATE_IDLE, -1);
            }
         }
         else if (_state == STATE_CONNECTED)
         {
            if ((now - lastRxMs) > (1500u * keepalive)) //no PINGRESP (or anything else) for 1.5 x keepalive
            {
               MG_ERROR(("%lu MQTT keepalive timeout", c->id));
               close();
               setState(STATE_IDLE, -1);
            }
            else if ((now - lastTxMs) >= (500u * keepalive)) //nothing sent for half the keepalive time
            {
               mg_mqtt_ping(c);
               lastTxMs = now;
            }
         }
         break;
      }

      case MG_EV_MQTT_OPEN:
      {
         const int code = *(const uint8_t *)data; //CONNACK return code
         lastRxMs = mg_millis();
         if (code == 0)
         {
            setState(STATE_CONNECTED, 0);
         }
         else
         {
            close(); //mongoose closes it anyway
            setState(STATE_IDLE, code);
         }
         break;
      }

      case MG_EV_MQTT_CMD:
         lastRxMs = mg_millis(); //PINGRESP etc.
         break;

      case MG_EV_ERROR:
         MG_ERROR(("%lu MQTT error: %s", c->id, (const char *)data));
         break;

      case MG_EV_CLOSE:
         connection = nullptr; //mongoose frees the connection
         _state = STATE_IDLE;
         setState(STATE_IDLE, -1);
         break;

      default:
         break;
      }
   }
} //namespace Mongoose
