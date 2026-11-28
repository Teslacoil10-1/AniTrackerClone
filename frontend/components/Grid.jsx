import React from 'react'
import Card from './Card'



const Grid = ({ animes }) => {
  return (
    <div className='weebGrid'>
        {animes.map((anime) => {
            return <Card key={anime.id}  params={anime}/>
        })}
    </div>
  )
}

export default Grid