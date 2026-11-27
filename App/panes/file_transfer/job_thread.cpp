#include "job_thread.h"
#include "file_transfer_model.h"
#include "transfer/task.h"
#include "network/network_manager.h"
#include "network/network_response.h"

#include <QDir>
namespace ady{
JobThread::JobThread(long long id,FileTransferModel *parent)
    : QThread(parent),m_siteid(id),m_task(nullptr)
{

}


void JobThread::run(){
    auto model = static_cast<FileTransferModel*>(this->parent());
    //site binding may change after one site has no waiting job any more
    long long siteid = m_siteid;
    while(true){
        auto item = model->take(siteid);
        {
            QMutexLocker locker(&m_taskMutex);
            m_siteid = siteid;
        }
        if(this->isInterruptionRequested()){
            break;
        }
        if(item==nullptr){
            continue;
        }
        //Task* task = nullptr;
        if(item->type()==FileTransferModelItem::Job){
            Task* task = new Task(item);
            {
                QMutexLocker locker(&m_taskMutex);
                m_task = task;
            }
            int ret = NetworkManager::getInstance()->exec(task);
            //qDebug()<<"222222222222"<<ret;

            if(ret==0){
                //ok
                //model->removeItem(m_task->siteid,m_task->id);//ok remove task
                emit finishTask(task->siteid,task->id);
            }else{
                //error
                //qDebug()<<"error:"<<m_task->errorMsg<<ret;
                //model->setItemFailed(m_task->siteid,m_task->id,m_task->errorMsg);//ok remove task
                emit errorTask(task->siteid,task->id,task->errorMsg);
            }
            {
                QMutexLocker locker(&m_taskMutex);
                m_task = nullptr;
            }
            delete task;
            //model->removeItem(item->parent()->id(),item->id());
        }else{
            //QList<FileTransferModelItem*> list;
            long long jobSiteId = item->parent()->id();
            long long id = item->id();
            const QString source = item->source();
            const QString destination = item->destination();
            if(item->mode()==FileTransferModelItem::Upload){
                //upload folder
                auto list = this->listLocal(source);
                //model->insertFrontAndRemove(siteid,id,list,FileTransferModelItem::Wait);
                emit uploadFolder(jobSiteId,id,list,FileTransferModelItem::Wait);
            }else{
                //download folder
                QString errorMsg;
                auto list = this->listRemote(jobSiteId,destination,&errorMsg);
                if(!errorMsg.isEmpty()){
                    //model->setItemFailed(siteid,id,errorMsg);//ok remove task
                    emit errorTask(jobSiteId,id,errorMsg);
                }else{
                    //model->insertFrontAndRemove(siteid,id,list,FileTransferModelItem::Wait);
                    emit donwloadFolder(jobSiteId,id,list,FileTransferModelItem::Wait);

                    //void finishTask(long long siteid,long long id);
                    //void uploadFolder(long long siteid,long long id,QFileInfoList list,int state);
                    //void donwloadFolder(long long siteid,long long id,QList<FileItem> list,int state);


                }
            }
        }

    }
}


void JobThread::abort(){
    QMutexLocker locker(&m_taskMutex);
    if(m_task!=nullptr){
        m_task->abort = true;
    }
}

void JobThread::abortTask(long long id){
    QMutexLocker locker(&m_taskMutex);
    if(m_task!=nullptr && m_task->id==id){
        m_task->abort = true;
    }
}


QFileInfoList JobThread::listLocal(const QString& source){
    QDir d(source);
    QFileInfoList lists = d.entryInfoList(QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name|QDir::DirsFirst);
    return lists;
}

QList<FileItem> JobThread::listRemote(long long siteid,const QString& destination,QString* errorMsg)
{
    QList<FileItem> list;
    auto request = NetworkManager::getInstance()->request(siteid);
    if(request!=nullptr){
        NetworkResponse* response = nullptr;
        if(request->isConnected()==false){
            response = request->link();
            bool status = response->status();
            if(!status){
                *errorMsg = response->errorMsg;
                if(errorMsg->isEmpty()){
                    *errorMsg = tr("Server connect failed");
                }
            }
            delete response;
            if(status==false){
                return list;
            }
        }
        response = request->tinyListDir(destination);
        if(response->errorCode==0){
            //ok
            list = response->parseList();
        }else{
            if(response->errorMsg.isEmpty()){
                *errorMsg = tr("Remote folder access failed");
            }else{
                *errorMsg = response->errorMsg;
            }
        }
        delete response;
    }
    return list;
}

}
